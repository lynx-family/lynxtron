// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_WINDOWLESS_RENDERER_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_WINDOWLESS_RENDERER_H_

#include <cstdint>
#include <memory>

#include "base/functional/callback.h"
#include "lynx/platform/embedder/public/lynx_windowless_renderer.h"
#include "shell/api/lynx_view/export/export_readback_buffer_pool.h"

namespace lynxtron {

class ExportWindowlessRenderer final
    : public lynx::pub::LynxWindowlessRenderer {
 public:
  static std::shared_ptr<ExportWindowlessRenderer> Create();
  ~ExportWindowlessRenderer() override;

  // Call on UI before the view detaches its headless engine.
  void StopPreparingFrames();

  // Keep layout preparation and drawing on the same clock during export.
  int64_t GetFrameTimeNs() const;
  void SetExportFrameTimeNs(int64_t frame_time_ns);
  void ClearExportFrameTime();

  using FrameCallback = base::OnceCallback<void(lynx_windowless_draw_result_e,
                                                int width,
                                                int height,
                                                ExportReadbackBuffer rgba)>;

  // Request on UI; the callback receives top-down RGBA pixels on UI.
  void CaptureFrame(FrameCallback callback);

  // Request on UI and report GPU draw completion without reading pixels.
  void DrawInitialFrame(
      base::OnceCallback<void(lynx_windowless_draw_result_e)> callback);

 private:
  ExportWindowlessRenderer();

  bool OnGLMakeCurrent() override;
  bool OnGLClearCurrent() override;
  bool OnGLPresent() override;
  uint32_t OnGLCreateFBO(int width, int height) override;
  void* OnGLProcResolver(const char* name) override;
  void OnPostTask(lynx_task_t task, uint64_t interval_nanoseconds) override;
  void OnInvalidate() override;
  void PrepareIfNeeded();
  void DrawFrame(bool read_pixels, FrameCallback callback);

  struct GLState;
  std::unique_ptr<GLState> gl_;
  const std::shared_ptr<ExportReadbackBufferPool> readback_pool_;
  int64_t last_export_frame_time_ns_ = 0;
  bool export_frame_active_ = false;
  bool draw_pending_ = false;
  bool needs_prepare_ = false;
  bool prepare_frames_enabled_ = true;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_WINDOWLESS_RENDERER_H_
