// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_windowless_renderer.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <dlfcn.h>

#include <algorithm>
#include <chrono>
#include <utility>

#include "base/functional/bind.h"
#include "base/task/bind_post_task.h"
#include "shell/common/global_thread.h"

namespace lynxtron {
namespace {

EGLDisplay GetHeadlessDisplay() {
  auto get_display = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
      eglGetProcAddress("eglGetPlatformDisplayEXT"));
  if (get_display) {
    EGLDisplay display =
        get_display(EGL_PLATFORM_SURFACELESS_MESA, nullptr, nullptr);
    if (display != EGL_NO_DISPLAY && eglInitialize(display, nullptr, nullptr)) {
      return display;
    }
  }
  EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  return display != EGL_NO_DISPLAY && eglInitialize(display, nullptr, nullptr)
             ? display
             : EGL_NO_DISPLAY;
}

ExportReadbackBuffer ReadPixels(const lynx_windowless_gl_frame_info_t& frame,
                                ExportReadbackBufferPool& pool) {
  if (!frame.fbo) {
    return {};
  }
  auto pixels = pool.Acquire(frame.width, frame.height);
  if (!pixels) {
    return {};
  }
  const size_t stride = static_cast<size_t>(frame.width) * 4;

  // Clay owns the GL state on this context between draw callbacks.
  constexpr GLenum pack_params[] = {GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH,
                                    GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS};
  GLint pack[4];
  GLint read_fbo, pack_buffer;
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
  glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack_buffer);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, frame.fbo);
  glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  for (size_t i = 0; i < 4; ++i) {
    glGetIntegerv(pack_params[i], &pack[i]);
    glPixelStorei(pack_params[i], i == 0 ? 4 : 0);
  }
  glReadPixels(0, 0, frame.width, frame.height, GL_RGBA, GL_UNSIGNED_BYTE,
               pixels->data());
  const GLenum error = glGetError();
  for (size_t i = 0; i < 4; ++i) {
    glPixelStorei(pack_params[i], pack[i]);
  }
  glBindBuffer(GL_PIXEL_PACK_BUFFER, pack_buffer);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, read_fbo);
  if (error != GL_NO_ERROR) {
    return {};
  }

  for (int y = 0; y < frame.height / 2; ++y) {
    auto row = pixels->begin() + y * stride;
    std::swap_ranges(row, row + stride,
                     pixels->begin() + (frame.height - 1 - y) * stride);
  }
  return pixels;
}

}  // namespace

struct ExportWindowlessRenderer::GLState {
  EGLDisplay display = EGL_NO_DISPLAY;
  EGLContext context = EGL_NO_CONTEXT;
  EGLSurface surface = EGL_NO_SURFACE;
  GLuint fbo = 0;
  GLuint color = 0;
  GLuint depth_stencil = 0;
  int width = 0;
  int height = 0;

  ~GLState() {
    // Destroying the unshared context releases its buffers. The EGL display
    // may still be in use by other windows.
    if (context != EGL_NO_CONTEXT) {
      if (eglGetCurrentContext() == context) {
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      }
      eglDestroyContext(display, context);
    }
    if (surface != EGL_NO_SURFACE) {
      eglDestroySurface(display, surface);
    }
  }

  bool Initialize() {
    display = GetHeadlessDisplay();
    constexpr EGLint config_attrs[] = {EGL_SURFACE_TYPE,
                                       EGL_PBUFFER_BIT,
                                       EGL_RENDERABLE_TYPE,
                                       EGL_OPENGL_ES3_BIT_KHR,
                                       EGL_RED_SIZE,
                                       8,
                                       EGL_GREEN_SIZE,
                                       8,
                                       EGL_BLUE_SIZE,
                                       8,
                                       EGL_ALPHA_SIZE,
                                       8,
                                       EGL_NONE};
    EGLConfig config;
    EGLint count;
    if (display == EGL_NO_DISPLAY ||
        !eglChooseConfig(display, config_attrs, &config, 1, &count) || !count) {
      return false;
    }
    constexpr EGLint surface_attrs[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    surface = eglCreatePbufferSurface(display, config, surface_attrs);
    if (surface == EGL_NO_SURFACE) {
      return false;
    }
    const EGLenum previous_api = eglQueryAPI();
    if (!eglBindAPI(EGL_OPENGL_ES_API)) {
      return false;
    }
    constexpr EGLint context_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3,
                                        EGL_NONE};
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attrs);
    eglBindAPI(previous_api);
    return context != EGL_NO_CONTEXT;
  }
};

ExportWindowlessRenderer::ExportWindowlessRenderer()
    : LynxWindowlessRenderer(kRendererTypeGLDirect),
      gl_(std::make_unique<GLState>()),
      readback_pool_(std::make_shared<ExportReadbackBufferPool>()) {}

ExportWindowlessRenderer::~ExportWindowlessRenderer() = default;

void ExportWindowlessRenderer::StopPreparingFrames() {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  prepare_frames_enabled_ = false;
  needs_prepare_ = false;
}

int64_t ExportWindowlessRenderer::GetFrameTimeNs() const {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  if (export_frame_active_) {
    return last_export_frame_time_ns_;
  }
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  const int64_t now_ns =
      std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
  // An offline export can advance the renderer clock ahead of real time.
  return std::max(now_ns, last_export_frame_time_ns_);
}

void ExportWindowlessRenderer::SetExportFrameTimeNs(int64_t frame_time_ns) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  last_export_frame_time_ns_ = frame_time_ns;
  export_frame_active_ = true;
}

void ExportWindowlessRenderer::ClearExportFrameTime() {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  export_frame_active_ = false;
}

std::shared_ptr<ExportWindowlessRenderer> ExportWindowlessRenderer::Create() {
  auto renderer =
      std::shared_ptr<ExportWindowlessRenderer>(new ExportWindowlessRenderer);
  if (!renderer->gl_->Initialize() || !renderer->SetSyncCompositor(true)) {
    return nullptr;
  }
  return renderer;
}

bool ExportWindowlessRenderer::OnGLMakeCurrent() {
  return eglMakeCurrent(gl_->display, gl_->surface, gl_->surface, gl_->context);
}

bool ExportWindowlessRenderer::OnGLClearCurrent() {
  return eglMakeCurrent(gl_->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                        EGL_NO_CONTEXT);
}

bool ExportWindowlessRenderer::OnGLPresent() {
  return true;  // Synchronous draws deliver their FBO through DemandDrawHw.
}

uint32_t ExportWindowlessRenderer::OnGLCreateFBO(int width, int height) {
  if (width <= 0 || height <= 0) {
    return 0;
  }
  if (width == gl_->width && height == gl_->height) {
    return gl_->fbo;
  }
  if (!gl_->fbo) {
    glGenFramebuffers(1, &gl_->fbo);
    glGenRenderbuffers(1, &gl_->color);
    glGenRenderbuffers(1, &gl_->depth_stencil);
  }
  GLint old_buffer, old_read, old_draw;
  glGetIntegerv(GL_RENDERBUFFER_BINDING, &old_buffer);
  glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &old_read);
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &old_draw);
  glBindFramebuffer(GL_FRAMEBUFFER, gl_->fbo);
  glBindRenderbuffer(GL_RENDERBUFFER, gl_->color);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                            GL_RENDERBUFFER, gl_->color);
  glBindRenderbuffer(GL_RENDERBUFFER, gl_->depth_stencil);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                            GL_RENDERBUFFER, gl_->depth_stencil);
  bool complete =
      glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE &&
      glGetError() == GL_NO_ERROR;
  glBindRenderbuffer(GL_RENDERBUFFER, old_buffer);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, old_read);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, old_draw);
  gl_->width = complete ? width : 0;
  gl_->height = complete ? height : 0;
  return complete ? gl_->fbo : 0;
}

void* ExportWindowlessRenderer::OnGLProcResolver(const char* name) {
  auto proc = eglGetProcAddress(name);
  return proc ? reinterpret_cast<void*>(proc) : dlsym(RTLD_DEFAULT, name);
}

void ExportWindowlessRenderer::OnPostTask(lynx_task_t task, uint64_t delay_ns) {
  GetUIThreadTaskRunner()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](std::weak_ptr<LynxWindowlessRenderer> weak, lynx_task_t task) {
            if (auto renderer = weak.lock()) {
              renderer->RunTask(task);
            }
          },
          weak_from_this(), task),
      base::Nanoseconds(delay_ns));
}

void ExportWindowlessRenderer::OnInvalidate() {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  if (prepare_frames_enabled_ && !needs_prepare_) {
    needs_prepare_ = true;
    GetUIThreadTaskRunner()->PostTask(
        FROM_HERE,
        base::BindOnce(&ExportWindowlessRenderer::PrepareIfNeeded,
                       std::static_pointer_cast<ExportWindowlessRenderer>(
                           shared_from_this())));
  }
}

void ExportWindowlessRenderer::PrepareIfNeeded() {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  if (prepare_frames_enabled_ && !draw_pending_ &&
      std::exchange(needs_prepare_, false)) {
    PrepareFrame(GetFrameTimeNs());
  }
}

void ExportWindowlessRenderer::CaptureFrame(FrameCallback callback) {
  DrawFrame(true, std::move(callback));
}

void ExportWindowlessRenderer::DrawInitialFrame(
    base::OnceCallback<void(lynx_windowless_draw_result_e)> callback) {
  auto on_draw = base::BindOnce(
      [](base::OnceCallback<void(lynx_windowless_draw_result_e)> callback,
         lynx_windowless_draw_result_e result, int, int,
         ExportReadbackBuffer) { std::move(callback).Run(result); },
      std::move(callback));
  DrawFrame(false, std::move(on_draw));
}

void ExportWindowlessRenderer::DrawFrame(bool read_pixels,
                                         FrameCallback callback) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  if (draw_pending_) {
    GetUIThreadTaskRunner()->PostTask(
        FROM_HERE,
        base::BindOnce(std::move(callback), kLynxWindowlessDrawRejected, 0, 0,
                       ExportReadbackBuffer()));
    return;
  }
  draw_pending_ = true;
  auto reply = base::BindPostTask(
      GetUIThreadTaskRunner(),
      base::BindOnce(
          [](std::shared_ptr<ExportWindowlessRenderer> renderer,
             FrameCallback callback, lynx_windowless_draw_result_e result,
             int width, int height, ExportReadbackBuffer pixels) {
            renderer->draw_pending_ = false;
            renderer->PrepareIfNeeded();
            std::move(callback).Run(result, width, height, std::move(pixels));
          },
          std::static_pointer_cast<ExportWindowlessRenderer>(
              shared_from_this()),
          std::move(callback)));
  struct DrawRequest {
    bool read_pixels;
    std::shared_ptr<ExportReadbackBufferPool> pool;
    FrameCallback reply;
  };
  DemandDrawHw(
      GetFrameTimeNs(),
      [](void* data, lynx_windowless_draw_result_e result,
         const lynx_windowless_gl_frame_info_t* frame) {
        std::unique_ptr<DrawRequest> request(static_cast<DrawRequest*>(data));
        ExportReadbackBuffer pixels;
        int width = 0;
        int height = 0;
        if (result == kLynxWindowlessDrawSubmitted) {
          if (!frame) {
            result = kLynxWindowlessDrawFailed;
          } else if (!request->read_pixels) {
            // A successful draw callback runs on Raster with GL current.
            glFinish();
            if (glGetError() != GL_NO_ERROR) {
              result = kLynxWindowlessDrawFailed;
            }
          } else {
            pixels = ReadPixels(*frame, *request->pool);
            if (!pixels) {
              result = kLynxWindowlessDrawFailed;
            } else {
              width = frame->width;
              height = frame->height;
            }
          }
        }
        std::move(request->reply).Run(result, width, height, std::move(pixels));
      },
      new DrawRequest{read_pixels, readback_pool_, std::move(reply)});
}

}  // namespace lynxtron
