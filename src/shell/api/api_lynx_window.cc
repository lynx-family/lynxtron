// Copyright 2025 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/api_lynx_window.h"

#include <array>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <memory>
#include <string_view>
#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/task/single_thread_task_runner.h"
#include "gin/converter.h"
#include "lynx/platform/embedder/public/capi/lynx_env_capi.h"
#include "shell/api/api_app.h"
#include "shell/api/api_lynx_template_bundle.h"
#include "shell/api/lynx_view/lynx_update_meta.h"
#include "shell/api/lynx_view/lynx_view.h"
#include "shell/api/lynx_view/lynx_view_builder.h"
#include "shell/api/lynx_view/testbench_replay_controller.h"
#include "shell/api/lynx_view/windowless_manager.h"
#include "shell/api/lynx_view_state_observer.h"
#include "shell/api/lynx_window_manager.h"
#include "shell/app/application.h"
#if ENABLE_HEADLESS
#include "shell/app/native_window_windowless.h"
#endif
#include "shell/app/window_list.h"
#include "shell/common/asar/archive.h"
#include "shell/common/asar/asar_util.h"
#include "shell/common/file_url_util.h"
#include "shell/common/gin_helper/constructor.h"
#include "shell/common/gin_helper/dictionary.h"
#include "shell/common/gin_helper/object_template_builder.h"
#include "shell/common/global_thread.h"
#include "shell/common/node_includes.h"
#include "shell/common/options_switches.h"
#include "shell/common/thread_restrictions.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "url/gurl.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>

#include <dwmapi.h>
#endif

namespace lynxtron {
namespace {

std::optional<std::string> ConvertDictionaryToJsonString(
    const gin_helper::Dictionary& json) {
  v8::Isolate* isolate = json.isolate();
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::String> json_string;
  if (!v8::JSON::Stringify(context, json.GetHandle()).ToLocal(&json_string)) {
    return std::nullopt;
  }
  return gin::V8ToString(isolate, json_string);
}

bool ExtractOptionalDictionary(v8::Isolate* isolate,
                               const gin_helper::Dictionary& options,
                               std::string_view key,
                               gin_helper::Dictionary* out) {
  v8::Local<v8::Value> value;
  if (!options.Get(key, &value) || value->IsUndefined() || value->IsNull()) {
    return false;
  }
  if (!value->IsObject()) {
    return false;
  }
  *out = gin_helper::Dictionary(isolate, value.As<v8::Object>());
  return true;
}

void AppendLynxPreferencePreload(const gin_helper::Dictionary& lynx_preference,
                                 std::vector<std::string>* preload_paths) {
  std::string preload;
  if (lynx_preference.Get("preload", &preload) && !preload.empty()) {
    preload_paths->push_back(preload);
  }
}

bool ExtractLoadDataOptions(gin::Arguments* args,
                            gin_helper::Dictionary* data,
                            gin_helper::Dictionary* global_props,
                            bool extract_export_options,
                            gin_helper::Dictionary* export_options) {
  v8::Isolate* isolate = args->isolate();
  *data = gin::Dictionary::CreateEmpty(isolate);
  *global_props = gin::Dictionary::CreateEmpty(isolate);

  if (args->Length() <= 0) {
    return true;
  }

  v8::Local<v8::Value> options_value;
  if (!args->GetNext(&options_value)) {
    return true;
  }
  if (options_value->IsUndefined() || options_value->IsNull()) {
    return true;
  }
  if (!options_value->IsObject()) {
    args->ThrowTypeError("options must be an object");
    return false;
  }

  gin_helper::Dictionary options(isolate, options_value.As<v8::Object>());
  if (!ExtractOptionalDictionary(isolate, options, "data", data) &&
      options.Has("data")) {
    args->ThrowTypeError("options.data must be an object");
    return false;
  }
  if (!ExtractOptionalDictionary(isolate, options, "globalProps",
                                 global_props) &&
      options.Has("globalProps")) {
    args->ThrowTypeError("options.globalProps must be an object");
    return false;
  }
  if (!extract_export_options) {
    return true;
  }

  auto context = isolate->GetCurrentContext();
  auto options_object = options.GetHandle();
  auto export_options_key =
      v8::String::NewFromUtf8Literal(isolate, "exportOptions");
  v8::Local<v8::Value> export_value = v8::Undefined(isolate);
  auto has_export_options =
      options_object->HasOwnProperty(context, export_options_key);
  if (has_export_options.IsNothing() ||
      (has_export_options.FromJust() &&
       !options_object->Get(context, export_options_key)
            .ToLocal(&export_value))) {
    return false;
  }

  if (export_value->IsUndefined()) {
    return true;
  }
  if (!export_value->IsObject() || export_value->IsArray() ||
      export_value->IsFunction()) {
    args->ThrowTypeError("options.exportOptions must be an object");
    return false;
  }
  *export_options =
      gin_helper::Dictionary(isolate, export_value.As<v8::Object>());
  return true;
}

bool ExtractTemplateDataObject(v8::Isolate* isolate,
                               v8::Local<v8::Value> value,
                               v8::Local<v8::Object>* out) {
  if (!value->IsObject()) {
    return false;
  }
  v8::Local<v8::Object> obj = value.As<v8::Object>();
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::String> key =
      v8::String::NewFromUtf8(isolate, "toObject").ToLocalChecked();
  v8::Local<v8::Value> to_object;
  if (obj->Get(context, key).ToLocal(&to_object) && to_object->IsFunction()) {
    v8::Local<v8::Function> fn = to_object.As<v8::Function>();
    v8::Local<v8::Value> result;
    if (!fn->Call(context, obj, 0, nullptr).ToLocal(&result)) {
      return false;
    }
    if (!result->IsObject()) {
      return false;
    }
    *out = result.As<v8::Object>();
    return true;
  }
  *out = obj;
  return true;
}

bool ShouldCreateWindowlessNativeWindow(const gin_helper::Dictionary& options) {
#if ENABLE_HEADLESS
  return options.ValueOrDefault(options::kWindowless, false);
#else
  return false;
#endif
}

std::unique_ptr<NativeWindow> CreateLynxNativeWindow(
    const gin_helper::Dictionary& options) {
  gin_helper::Handle<api::BaseWindow> parent;
  NativeWindow* parent_window = nullptr;
  if (options.Get("parent", &parent) && !parent.IsEmpty()) {
    parent_window = parent->window();
  }

  if (ShouldCreateWindowlessNativeWindow(options)) {
#if ENABLE_HEADLESS
    return std::make_unique<NativeWindowWindowless>(options, parent_window);
#endif
  }

  return std::unique_ptr<NativeWindow>(
      NativeWindow::Create(options, parent_window));
}

std::string ToDirectoryFileUrl(const base::FilePath& path) {
  std::string directory_url = FilePathToFileURL(path.DirName()).spec();
  if (!directory_url.empty() && directory_url.back() != '/') {
    directory_url.push_back('/');
  }
  return directory_url;
}

struct LynxContentMetrics {
  float width;
  float height;
  float device_pixel_ratio;
};

LynxContentMetrics GetLynxContentMetrics(NativeWindow* window) {
  const float device_pixel_ratio = window->GetDevicePixelRatio();
  float width = window->GetContentSize().width();
  float height = window->GetContentSize().height();
#if BUILDFLAG(IS_WIN)
  if (window->IsWindowless()) {
    return {.width = width,
            .height = height,
            .device_pixel_ratio = device_pixel_ratio};
  }
  RECT client_rect{};
  ::GetClientRect(window->GetNativeWindowHandle(), &client_rect);
  width = static_cast<float>(client_rect.right - client_rect.left) /
          device_pixel_ratio;
  height = static_cast<float>(client_rect.bottom - client_rect.top) /
           device_pixel_ratio;
#endif
  return {.width = width,
          .height = height,
          .device_pixel_ratio = device_pixel_ratio};
}

bool PrepareWindowlessTemplateLoad(WindowlessManager* manager,
                                   NativeWindow* window,
                                   const gin_helper::Dictionary& options,
                                   std::string& global_props) {
  if (!manager) {
    return true;
  }
  const auto metrics = GetLynxContentMetrics(window);
  const auto pixel_size = gfx::ToRoundedSize(
      gfx::SizeF(metrics.width * metrics.device_pixel_ratio,
                 metrics.height * metrics.device_pixel_ratio));
  return manager->OnTemplateLoad(options, pixel_size, global_props);
}

void SyncLynxViewport(LynxView* lynx_view, const LynxContentMetrics& metrics) {
  lynx_view->SetFrame(0, 0, metrics.width, metrics.height);
}

void SyncLynxScreenMetrics(LynxView* lynx_view,
                           const LynxContentMetrics& metrics) {
  lynx_view->UpdateScreenMetrics(metrics.width, metrics.height,
                                 metrics.device_pixel_ratio);
}

#if BUILDFLAG(IS_WIN)
void UpdateFramebufferTransparency(HWND window) {
  BOOL enabled;
  if (SUCCEEDED(::DwmIsCompositionEnabled(&enabled)) && enabled) {
    HRGN region = ::CreateRectRgn(0, 0, -1, -1);
    DWM_BLURBEHIND bb = {0};
    bb.dwFlags = DWM_BB_ENABLE | DWM_BB_BLURREGION;
    bb.hRgnBlur = region;
    bb.fEnable = TRUE;

    if (SUCCEEDED(::DwmEnableBlurBehindWindow(window, &bb))) {
      // Decorated windows don't repaint the transparent background
      // leaving a trail behind animations
      // HACK: Making the window layered with a transparency color key
      //       seems to fix this.  Normally, when specifying
      //       a transparency color key to be used when composing the
      //       layered window, all pixels painted by the window in this
      //       color will be transparent.  That doesn't seem to be the
      //       case anymore, at least when used with blur behind window
      //       plus negative region.
      LONG exStyle = ::GetWindowLongW(window, GWL_EXSTYLE);
      exStyle |= WS_EX_LAYERED;
      ::SetWindowLongW(window, GWL_EXSTYLE, exStyle);
      ::SetLayeredWindowAttributes(window, 0x0, 255, LWA_ALPHA);
    } else {
      LONG exStyle = ::GetWindowLongW(window, GWL_EXSTYLE);
      exStyle &= ~WS_EX_LAYERED;
      ::SetWindowLongW(window, GWL_EXSTYLE, exStyle);
      ::RedrawWindow(window, NULL, NULL,
                     RDW_ERASE | RDW_INVALIDATE | RDW_FRAME);
    }
    ::DeleteObject(region);
  }
}
#endif /*  */

}  // namespace

namespace api {
const std::string kLynxError = "--lynx-error";
enum class ErrorCode : int32_t { kOK = 0, kFatalError = 100 };

LynxWindow::LynxWindow(gin::Arguments* args,
                       const gin_helper::Dictionary& options)
    : BaseWindow(args->isolate(), options, CreateLynxNativeWindow(options)) {
  InitWithArgs(args);
  options.Get("softwareRendering", &software_render_);

  window()->InitFromOptions(options);

  gin_helper::Dictionary lynx_preference;
  if (ExtractOptionalDictionary(args->isolate(), options,
                                options::kLynxPreference, &lynx_preference)) {
    AppendLynxPreferencePreload(lynx_preference, &node_integration_preload_);
    gin_helper::Dictionary group;
    if (lynx_preference.Get("lynxGroup", &group)) {
      auto& preference = lynx_group_.emplace();
      group.Get("groupId", &preference.id);
      group.Get("groupName", &preference.name);
      group.Get("preloadJSPaths", &preference.preload_js_paths);
      for (auto& path : preference.preload_js_paths) {
        GURL url(path);
        path = url.SchemeIsFile()
                   ? url.spec()
                   : FilePathToFileURL(base::FilePath::FromUTF8Unsafe(path))
                         .spec();
      }
    }
  }

  // transparent
  bool transparent = false;
  options.Get(options::kTransparent, &transparent);
#if BUILDFLAG(IS_WIN)
  if (transparent && !window_->IsWindowless()) {
    UpdateFramebufferTransparency(window_->GetNativeWindowHandle());
    ::SetLayeredWindowAttributes(window_->GetNativeWindowHandle(), RGB(0, 0, 0),
                                 255, LWA_COLORKEY);
  }
#endif
  // init lynx env.
  lynx_env_set_devtool_app_info("sdkVersion", lynx_env_get_sdk_version());
  auto* application = lynxtron::Application::Get();
  lynx_env_set_devtool_app_info("appId", application->GetAppId().c_str());
  lynx_env_set_devtool_app_info("App", application->GetName().c_str());
  auto& registry = GetGlobalDelegateRegistry();
  auto it = registry.find(kLynxViewStateObserverName);
  if (it != registry.end()) {
    auto delegate = it->second.CreateDelegate();
    if (delegate) {
      lynx_view_state_observer_ = std::unique_ptr<LynxViewStateObserver>(
          reinterpret_cast<LynxViewStateObserver*>(delegate.release()));
    }
  }
  LynxWindowManager::GetInstance()->RegisterLynxWindow(GetWeakPtr());
}

LynxWindow::~LynxWindow() {
  LynxWindowManager::GetInstance()->UnregisterLynxWindow(GetWeakPtr());
  auto manager = std::move(windowless_manager_);
  if (manager) {
    manager->OnDestroy();
  }
  lynx_view_.reset();
}

void LynxWindow::ReportJSError(const std::string& error_info) {
  if (lynx_view_state_observer_) {
    lynx_view_state_observer_->ReportJSError(error_info);
  }
}

void LynxWindow::ConfigJSBase(const std::string& js_base) {
  if (lynx_view_state_observer_) {
    lynx_view_state_observer_->ConfigJSBase(js_base);
  }
}

void LynxWindow::CustomReport(const std::string& custom_data) {
  if (lynx_view_state_observer_) {
    lynx_view_state_observer_->CustomReport(custom_data);
  }
}

bool LynxWindow::ComputeRenderActive() const {
  return lynx_view_ != nullptr && window_ != nullptr && !window_->IsClosed() &&
         window_->IsVisible();
}

void LynxWindow::SyncRenderActiveState() {
  const bool render_active = ComputeRenderActive();
  if (render_active == last_render_active_) {
    return;
  }

  last_render_active_ = render_active;
  if (!lynx_view_) {
    return;
  }

  if (render_active) {
    lynx_view_->EnterForeground();
  } else {
    lynx_view_->EnterBackground();
  }
}

void LynxWindow::OnWindowBlur() {
  BaseWindow::OnWindowBlur();
}

void LynxWindow::OnWindowFocus() {
  if (lynx_view_) {
    lynx_view_->Focus();
  }
  BaseWindow::OnWindowFocus();
}

void LynxWindow::OnWindowIsKeyChanged(bool is_key) {}

#if ENABLE_TESTBENCH_REPLAY
void LynxWindow::ResizeForTestbenchReplay(double width, double height) {
  if (!window_ || width <= 0.0f || height <= 0.0f) {
    return;
  }
  window_->SetSize(gfx::Size(static_cast<int>(std::ceil(width)),
                             static_cast<int>(std::ceil(height))),
                   false);
  if (lynx_view_) {
    const auto metrics = GetLynxContentMetrics(window_.get());
    SyncLynxScreenMetrics(lynx_view_.get(), metrics);
    SyncLynxViewport(lynx_view_.get(), metrics);
  }
}
#endif

void LynxWindow::OnWindowResize() {
  if (IsMinimized()) {
    return;
  }

#if BUILDFLAG(IS_WIN)
  // Update LynxView native window size to match client area
  if (lynx_view_ && !window_->IsWindowless()) {
    RECT win_rect{};
    ::GetClientRect(window_->GetNativeWindowHandle(), &win_rect);
    HWND lynx_hwnd = reinterpret_cast<HWND>(lynx_view_->GetNativeWindow());
    if (lynx_hwnd) {
      const int w = win_rect.right - win_rect.left;
      const int h = win_rect.bottom - win_rect.top;
      MoveWindow(lynx_hwnd, win_rect.left, win_rect.top, w, h, FALSE);
    }
  }
#endif

  if (lynx_view_) {
    const auto metrics = GetLynxContentMetrics(window_.get());
    // During sizing, only adjust frame to keep visual coverage; defer metrics.
    SyncLynxViewport(lynx_view_.get(), metrics);
#if BUILDFLAG(IS_WIN)
    if (HWND lynx_hwnd =
            reinterpret_cast<HWND>(lynx_view_->GetNativeWindow())) {
      ::InvalidateRect(lynx_hwnd, nullptr, FALSE);
    }
#endif
    if (!window_->IsInSizeMove()) {
      SyncLynxScreenMetrics(lynx_view_.get(), metrics);
    }
  }
  BaseWindow::OnWindowResize();
}

void LynxWindow::OnWindowResized() {
  if (lynx_view_) {
    const auto metrics = GetLynxContentMetrics(window_.get());
    SyncLynxScreenMetrics(lynx_view_.get(), metrics);
    SyncLynxViewport(lynx_view_.get(), metrics);
#if BUILDFLAG(IS_WIN)
    if (HWND lynx_hwnd =
            reinterpret_cast<HWND>(lynx_view_->GetNativeWindow())) {
      ::InvalidateRect(lynx_hwnd, nullptr, FALSE);
    }
#endif
    lynx_view_->Focus();
  }
  BaseWindow::OnWindowResized();
}

void LynxWindow::OnWindowRestore() {
  SyncRenderActiveState();
  BaseWindow::OnWindowRestore();
}

void LynxWindow::OnWindowMinimize() {
  SyncRenderActiveState();
  BaseWindow::OnWindowMinimize();
}

void LynxWindow::OnWindowMove() {
  BaseWindow::OnWindowMove();
}

void LynxWindow::OnWindowWillMove(const gfx::Rect& new_bounds,
                                  bool& prevent_default) {
  BaseWindow::OnWindowWillMove(new_bounds, prevent_default);
}

void LynxWindow::OnWindowLeaveFullScreen() {
  BaseWindow::OnWindowLeaveFullScreen();
}

void LynxWindow::OnWindowClosed() {
  SyncRenderActiveState();
  auto manager = std::move(windowless_manager_);
  if (manager) {
    manager->OnDestroy();
  }
  lynx_view_.reset();
  manager.reset();
  BaseWindow::OnWindowClosed();
}

#if BUILDFLAG(IS_WIN)
void LynxWindow::OnWindowMessage(UINT message, WPARAM w_param, LPARAM l_param) {
  switch (message) {
    case WM_DPICHANGED: {
      if (!lynx_view_) {
        break;
      }
      if (HWND lynx_hwnd =
              reinterpret_cast<HWND>(lynx_view_->GetNativeWindow())) {
        // #define WM_DPICHANGED_BEFOREPARENT       0x02E2
        ::SendMessage(lynx_hwnd, 0x02E2, 0, 0);
      }
    } break;
    default:
      break;
  }
  BaseWindow::OnWindowMessage(message, w_param, l_param);
}
#endif

void LynxWindow::CloseImmediately() {
  // Close all child windows before closing current window.
  v8::Locker locker(isolate());
  v8::HandleScope handle_scope(isolate());
  for (v8::Local<v8::Value> value : child_windows_.Values(isolate())) {
    gin_helper::Handle<LynxWindow> child;
    if (gin::ConvertFromV8(isolate(), value, &child) && !child.IsEmpty()) {
      child->window()->CloseImmediately();
    }
  }
  if (lynx_view_ && last_render_active_) {
    lynx_view_->EnterBackground();
    last_render_active_ = false;
  }
  // Keep the manager alive through view teardown even if OnWindowClosed runs.
  auto manager = std::move(windowless_manager_);
  if (manager) {
    manager->OnDestroy();
  }
  auto lynx_view = std::move(lynx_view_);
  BaseWindow::CloseImmediately();

  if (manager) {
    // The second member is destroyed first, keeping the manager alive for
    // the view's native factories during teardown.
    base::SingleThreadTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE,
        std::make_unique<std::pair<std::unique_ptr<WindowlessManager>,
                                   std::unique_ptr<LynxView>>>(
            std::move(manager), std::move(lynx_view)));
  } else if (lynx_view) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->DeleteSoon(
        FROM_HERE, lynx_view.release());
  }

  // Do not sent "unresponsive" event after window is closed.
  // window_unresponsive_closure_.Cancel();
}

void LynxWindow::Focus() {
  if (lynx_view_) {
    lynx_view_->Focus();
  }
  BaseWindow::Focus();
}

void LynxWindow::Blur() {
  BaseWindow::Blur();
}

bool LynxWindow::EnsureLynxView(const std::string* testbench_url) {
#if ENABLE_TESTBENCH_REPLAY
  const bool requested_testbench = testbench_url != nullptr;
  if (lynx_view_ && (lynx_view_is_testbench_ || requested_testbench)) {
    if (last_render_active_) {
      lynx_view_->EnterBackground();
    }
    auto manager = std::move(windowless_manager_);
    if (manager) {
      manager->OnDestroy();
    }
    lynx_view_.reset();
    last_render_active_ = false;
    lynx_view_is_testbench_ = false;
  }
#else
  (void)testbench_url;
#endif

  if (lynx_view_) {
    return true;
  }

  const auto metrics = GetLynxContentMetrics(window_.get());

  LynxViewBuilder builder;
  builder
      .SetScreenSize(metrics.width, metrics.height, metrics.device_pixel_ratio)
      .SetFrame(0, 0, metrics.width, metrics.height)
      .SetNodeIntegrationPreload(node_integration_preload_)
      .SetLynxWindow(GetWeakPtr())
      .SetLynxGroup(lynx_group_);
#if ENABLE_TESTBENCH_REPLAY
  if (testbench_url) {
    builder.SetTestbenchReplayUrl(*testbench_url);
  }
#endif
  if (window_->IsWindowless()) {
#if ENABLE_HEADLESS
    windowless_manager_ =
        WindowlessManager::CreateWindowlessManager(windowless_mode_);
    if (!windowless_manager_) {
      LOG(ERROR) << "Failed to create the requested windowless manager";
      return false;
    }
    windowless_manager_->SetExportCompletionCallback(
        base::BindRepeating(&LynxWindow::OnExportComplete, GetWeakPtr()));
    builder.SetWindowlessRenderer(windowless_manager_->renderer());
    if (auto monitor = windowless_manager_->vsync_monitor()) {
      builder.SetCustomVSyncMonitor(std::move(monitor));
    }
    if (auto fetcher = windowless_manager_->resource_fetcher()) {
      builder.SetGenericResourceFetcher(std::move(fetcher));
    }
    windowless_manager_->RegisterNativeModules(builder.GetNativeBuilder());
#endif
  } else {
    builder.SetParent(window_->GetNativeWindowHandle())
        .SetEnableSoftwareRendering(software_render_);
  }

  if (lynx_view_state_observer_) {
    lynx_view_state_observer_->OnPreLynxViewCreate(&builder);
  }
  lynx_view_ = builder.Build();
  if (windowless_manager_ && lynx_view_) {
    windowless_manager_->OnLynxViewCreated(lynx_view_.get());
  }
#if ENABLE_TESTBENCH_REPLAY
  lynx_view_is_testbench_ = requested_testbench;
#endif
  lynx_view_->SetClient(weak_factory_.GetWeakPtr());
  SyncRenderActiveState();

  if (data_str_.has_value() || global_props_.has_value()) {
    auto meta = std::make_shared<lynxtron::LynxUpdateMeta>();
    if (data_str_.has_value()) {
      meta->SetUpdateData(data_str_.value());
    }
    if (global_props_.has_value()) {
      meta->SetGlobalProps(global_props_.value());
    }
    lynx_view_->UpdateData(std::move(meta));
  }
  data_str_.reset();
  global_props_.reset();
  return true;
}

void LynxWindow::SetFpsMonitorEnabled(bool enabled,
                                      uint32_t sample_interval_millis) {
  bool state_changed = enable_fps_monitor_ != enabled;
  enable_fps_monitor_ = enabled;
  sample_interval_millis_ = sample_interval_millis;
  if (state_changed) {
    StartFpsMonitorTask();
  }
}

void LynxWindow::StartFpsMonitorTask() {
  GetUIThreadTaskRunner()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<LynxWindow> window) {
            if (!window) {
              return;
            }
            window->EmitFpsEvent();
            if (window->enable_fps_monitor_) {
              window->StartFpsMonitorTask();
            }
          },
          GetWeakPtr()),
      base::Milliseconds(sample_interval_millis_));
}

void LynxWindow::EmitFpsEvent() {
  if (last_frame_timings_.empty()) {
    return;
  }
  v8::HandleScope handle_scope(isolate());
  v8::Local<v8::Value> arg = gin::ConvertToV8(isolate(), last_frame_timings_);

  last_frame_timings_.clear();
  Emit("frame-timings", arg);
}

void LynxWindow::OnWindowShow() {
  SyncRenderActiveState();
  BaseWindow::OnWindowShow();
}

void LynxWindow::OnWindowHide() {
  SyncRenderActiveState();
  BaseWindow::OnWindowHide();
}

bool LynxWindow::LoadFile(const std::string& path, gin::Arguments* args) {
  base::FilePath local_path;
  if (!FileURLToFilePath(
          FilePathToFileURL(base::FilePath::FromUTF8Unsafe(path)),
          &local_path)) {
    LOG(ERROR) << "Invalid file path: " << path;
    return false;
  }
  base::FilePath asar_path, relative_path;
  if (!base::PathExists(local_path)) {
    // if file exists in asar
    if (!asar::GetAsarArchivePath(local_path, &asar_path, &relative_path)) {
      LOG(ERROR) << "File not found path: " << path;
      return false;
    }
    std::shared_ptr<asar::Archive> archive =
        asar::GetOrCreateAsarArchive(asar_path);
    asar::Archive::FileInfo info;
    if (!archive || !archive->GetFileInfo(relative_path, &info)) {
      LOG(ERROR) << "File not found in asar: " << path;
      return false;
    }
  }

  gin_helper::Dictionary data;
  gin_helper::Dictionary global_props;
  gin_helper::Dictionary export_options;
  if (!ExtractLoadDataOptions(args, &data, &global_props,
                              windowless_mode_ == WindowlessMode::kExport &&
                                  window_->IsWindowless(),
                              &export_options)) {
    return false;
  }

  if (!EnsureLynxView()) {
    return false;
  }
  auto data_json = ConvertDictionaryToJsonString(data);
  if (!data_json.has_value()) {
    return false;
  }
  auto props_json = ConvertDictionaryToJsonString(global_props);
  if (!props_json.has_value()) {
    return false;
  }
  if (global_props.IsEmptyObject()) {
    props_json->clear();
  }
  if (!PrepareWindowlessTemplateLoad(windowless_manager_.get(), window_.get(),
                                     export_options, *props_json)) {
    return false;
  }

  SetTemplateResourceBaseFromFile(local_path);
  lynx_view_->LoadFile(local_path.AsUTF8Unsafe(), data_json.value(),
                       *props_json);
  return true;
}

bool LynxWindow::LoadUrl(const std::string& url, gin::Arguments* args) {
  GURL parsed_url(url);
  if (parsed_url.SchemeIsFile()) {
    base::FilePath local_path;
    if (!FileURLToFilePath(parsed_url, &local_path)) {
      LOG(ERROR) << "Invalid file URL: " << url;
      return false;
    }
    return LoadFile(local_path.AsUTF8Unsafe(), args);
  }

  gin_helper::Dictionary data;
  gin_helper::Dictionary global_props;
  gin_helper::Dictionary export_options;
  if (!ExtractLoadDataOptions(args, &data, &global_props,
                              windowless_mode_ == WindowlessMode::kExport &&
                                  window_->IsWindowless(),
                              &export_options)) {
    return false;
  }

#if ENABLE_TESTBENCH_REPLAY
  const std::string* testbench_url = IsTestbenchReplayUrl(url) ? &url : nullptr;
#else
  const std::string* testbench_url = nullptr;
#endif
  if (!EnsureLynxView(testbench_url)) {
    return false;
  }

  auto data_json = ConvertDictionaryToJsonString(data);
  if (!data_json.has_value()) {
    return false;
  }
  auto props_json = ConvertDictionaryToJsonString(global_props);
  if (!props_json.has_value()) {
    return false;
  }
  if (global_props.IsEmpty()) {
    props_json->clear();
  }
  if (!PrepareWindowlessTemplateLoad(windowless_manager_.get(), window_.get(),
                                     export_options, *props_json)) {
    return false;
  }

  SetTemplateResourceBaseFromUrl(url);
  lynx_view_->LoadURL(url, data_json.value(), *props_json);
  return true;
}

bool LynxWindow::LoadBundle(gin::Arguments* args) {
  v8::Isolate* isolate = args->isolate();
  v8::HandleScope handle_scope(isolate);

  api::LynxTemplateBundle* wrapper = nullptr;
  if (!args->GetNext(&wrapper) || wrapper == nullptr) {
    args->ThrowTypeError("loadBundle requires a LynxTemplateBundle instance");
    return false;
  }

  gin_helper::Dictionary data;
  gin_helper::Dictionary global_props;
  gin_helper::Dictionary export_options;
  if (!ExtractLoadDataOptions(args, &data, &global_props,
                              windowless_mode_ == WindowlessMode::kExport &&
                                  window_->IsWindowless(),
                              &export_options)) {
    return false;
  }

  if (!EnsureLynxView()) {
    return false;
  }

  auto data_json = ConvertDictionaryToJsonString(data);
  if (!data_json.has_value()) {
    return false;
  }
  auto props_json = ConvertDictionaryToJsonString(global_props);
  if (!props_json.has_value()) {
    return false;
  }
  if (global_props.IsEmpty()) {
    props_json->clear();
  }
  if (!PrepareWindowlessTemplateLoad(windowless_manager_.get(), window_.get(),
                                     export_options, *props_json)) {
    return false;
  }

  current_resource_base_url_.reset();
  current_resource_base_is_file_ = false;
  lynx_view_->LoadBundle(wrapper->GetImpl(), data_json.value(), *props_json);
  return true;
}

std::string LynxWindow::ResolveResourceUrl(
    const std::string& resource_url) const {
  if (resource_url.empty()) {
    return resource_url;
  }

  GURL resource(resource_url);
  if (resource.is_valid() && resource.has_scheme()) {
    return resource.spec();
  }

  if (!current_resource_base_url_.has_value()) {
    return resource_url;
  }

  GURL base_url(current_resource_base_url_.value());
  if (!base_url.is_valid()) {
    return resource_url;
  }

  std::string relative = resource_url;
  if (current_resource_base_is_file_) {
    while (!relative.empty() && relative.front() == '/') {
      relative.erase(relative.begin());
    }
  }

  GURL resolved = base_url.Resolve(relative);
  return resolved.is_valid() ? resolved.spec() : resource_url;
}

void LynxWindow::SetTemplateResourceBaseFromFile(const base::FilePath& path) {
  current_resource_base_url_ = ToDirectoryFileUrl(path);
  current_resource_base_is_file_ = true;
}

void LynxWindow::SetTemplateResourceBaseFromUrl(const std::string& url) {
  current_resource_base_url_ = url;
  current_resource_base_is_file_ = false;
}

bool LynxWindow::ReloadTemplate(const gin_helper::Dictionary& data,
                                const gin_helper::Dictionary& global_props) {
  if (!lynx_view_) {
    return false;
  }

  auto data_string = ConvertDictionaryToJsonString(data);
  if (!data_string.has_value()) {
    return false;
  }

  auto global_props_string = ConvertDictionaryToJsonString(global_props);
  if (!global_props_string.has_value()) {
    return false;
  }

  lynx_view_->ReloadTemplate(data_string.value(), global_props_string.value());
  return true;
}

bool LynxWindow::UpdateData(const gin_helper::Dictionary& data,
                            const gin_helper::Dictionary& global_props) {
  auto data_string = ConvertDictionaryToJsonString(data);
  if (!data_string.has_value()) {
    return false;
  }

  auto global_props_string = ConvertDictionaryToJsonString(global_props);
  if (!global_props_string.has_value()) {
    return false;
  }

  if (!lynx_view_) {
    data_str_ = std::move(data_string);
    global_props_ = std::move(global_props_string);
  } else {
    lynx_view_->UpdateData(data_string.value(), global_props_string.value());
  }
  return true;
}

bool LynxWindow::SetGlobalProps(const gin_helper::Dictionary& global_props) {
  auto global_props_string = ConvertDictionaryToJsonString(global_props);
  if (!global_props_string.has_value()) {
    return false;
  }

  if (!lynx_view_) {
    global_props_ = std::move(global_props_string);
  } else {
    auto impl = std::make_shared<lynxtron::LynxUpdateMeta>();
    impl->SetGlobalProps(global_props_string.value());
    lynx_view_->UpdateData(std::move(impl));
  }
  return true;
}

bool LynxWindow::UpdateMetaData(gin::Arguments* args) {
  v8::Isolate* isolate = args->isolate();
  v8::HandleScope handle_scope(isolate);

  gin_helper::Dictionary meta;
  if (!args->GetNext(&meta)) {
    args->ThrowTypeError("updateMetaData requires a LynxUpdateMeta instance");
    return false;
  }

  v8::Local<v8::Value> update_data_value;
  bool has_update_data = meta.Get("updateData", &update_data_value);
  v8::Local<v8::Value> global_props_value;
  bool has_global_props = meta.Get("globalProps", &global_props_value);
  if (!has_update_data && !has_global_props) {
    args->ThrowTypeError(
        "updateMetaData requires meta.updateData or meta.globalProps");
    return false;
  }

  std::optional<std::string> update_data_json;
  if (has_update_data) {
    v8::Local<v8::Object> update_data_object;
    if (!ExtractTemplateDataObject(isolate, update_data_value,
                                   &update_data_object)) {
      args->ThrowTypeError(
          "updateMetaData requires meta.updateData as an object");
      return false;
    }
    gin_helper::Dictionary update_data_dict(isolate, update_data_object);
    update_data_json = ConvertDictionaryToJsonString(update_data_dict);
    if (!update_data_json.has_value()) {
      return false;
    }
  }

  std::optional<std::string> global_props_json;
  if (has_global_props) {
    v8::Local<v8::Object> global_props_object;
    if (!ExtractTemplateDataObject(isolate, global_props_value,
                                   &global_props_object)) {
      args->ThrowTypeError(
          "updateMetaData requires meta.globalProps as an object");
      return false;
    }
    gin_helper::Dictionary global_props_dict(isolate, global_props_object);
    global_props_json = ConvertDictionaryToJsonString(global_props_dict);
    if (!global_props_json.has_value()) {
      return false;
    }
  }

  if (!lynx_view_) {
    if (update_data_json.has_value()) {
      data_str_ = std::move(update_data_json);
    }
    if (global_props_json.has_value()) {
      global_props_ = std::move(global_props_json);
    }
    return true;
  }

  auto impl = std::make_shared<lynxtron::LynxUpdateMeta>();
  if (update_data_json.has_value()) {
    impl->SetUpdateData(std::move(update_data_json).value());
  }
  if (global_props_json.has_value()) {
    impl->SetGlobalProps(std::move(global_props_json).value());
  }
  lynx_view_->UpdateData(std::move(impl));
  return true;
}

void LynxWindow::OnPageStart(std::string_view url) {
  // Emit("on-page-start", url);
  if (lynx_view_state_observer_) {
    lynx_view_state_observer_->SetInstanceId(
        reinterpret_cast<int64_t>(lynx_view_.get()));
    lynx_view_state_observer_->OnPageStart(url);
  }
}

/**
 * page load success
 */
void LynxWindow::OnLoadSuccess() {
  Emit("ready-to-show");
}

/**
 * first screen layout complete
 */
void LynxWindow::OnFirstScreen() {
  if (windowless_manager_) {
    windowless_manager_->OnFirstScreen();
  }
  Emit("on-first-screen");
}

void LynxWindow::OnExportComplete(const std::string& output_path,
                                  const std::string& error) {
  v8::HandleScope handle_scope(isolate());
  auto result = gin_helper::Dictionary::CreateEmpty(isolate());
  result.Set("outputPath", output_path);
  result.Set("success", error.empty());
  if (!error.empty()) {
    result.Set("error", error);
  }
  EmitWithoutEvent("export-complete", result.GetHandle());
}

void LynxWindow::OnDestroy() {}

/**
 * notify JS Runtime initialization complete
 */
void LynxWindow::OnRuntimeReady() {}

void LynxWindow::OnReceivedError(int error_code, std::string_view message) {
  if (windowless_manager_) {
    windowless_manager_->OnReceivedError(error_code, message);
  }
  if (lynx_view_state_observer_) {
    lynx_view_state_observer_->OnReceivedError(error_code, message);
  }
  ReportErrorToNode(kLynxError, error_code, std::string(message));
}

void LynxWindow::OnTimingSetup(std::string_view timing_info) {
  // Emit("on-timing-setup", timing_info);
}

void LynxWindow::OnTimingUpdate(std::string_view timing_info,
                                std::string_view update_timing,
                                std::string_view update_flag) {
  // Emit("on-timing-update", timing_info, update_timing, update_flag);
}

void LynxWindow::OnEnterForeground() {
  // Emit("on-enter-foreground");
}

void LynxWindow::OnEnterBackground() {
  // Emit("on-enter-background");
}

void LynxWindow::OnFrameTiming(int64_t frame_start_time_in_ns,
                               int64_t frame_finish_time_in_ns) {
  if (!enable_fps_monitor_) {
    return;
  }
  last_frame_timings_.emplace_back(std::initializer_list<int64_t>{
      frame_start_time_in_ns, frame_finish_time_in_ns});
}

void LynxWindow::OnDataUpdated() {
  // Emit("on-data-updated");
}

void LynxWindow::OnPageUpdated() {
  // Emit("on-page-updated");
}

void LynxWindow::ReportErrorToNode(const std::string& error_type,
                                   const int32_t error_code,
                                   const std::string& message) {
  GlobalThread::GetUIThreadTaskRunner()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<LynxWindow> window, const std::string& error_type,
             int32_t error_code, const std::string& message) {
            if (window) {
              window->Emit("receive-lynx-window-error", error_type, error_code,
                           message);
            }
          },
          GetWeakPtr(), error_type, error_code, message));
}

bool LynxWindow::SendGlobalEvent(const std::string& name,
                                 const gin_helper::Dictionary& json) {
  if (!lynx_view_) {
    return false;
  }

  auto json_string = ConvertDictionaryToJsonString(json);
  if (!json_string.has_value()) {
    return false;
  }

  lynx_view_->SendGlobalEvent(name, json_string.value());
  return true;
}

bool LynxWindow::SendTouchEvent(const std::string& name,
                                int32_t tag,
                                gin::Arguments* args) {
  constexpr std::array kCoordinateKeys = {"x",       "y",     "clientX",
                                          "clientY", "pageX", "pageY"};
  float coordinates[kCoordinateKeys.size()] = {};
  v8::Local<v8::Value> options_value;
  if (args->GetNext(&options_value) && !options_value->IsUndefined()) {
    if (!options_value->IsObject() || options_value->IsArray()) {
      args->ThrowTypeError("coordinates must be an object");
      return false;
    }
    gin::Dictionary options(args->isolate(), options_value.As<v8::Object>());
    for (size_t i = 0; i < kCoordinateKeys.size(); ++i) {
      v8::Local<v8::Value> value;
      if (!options.Get(kCoordinateKeys[i], &value)) {
        return false;
      }
      if (value->IsUndefined()) {
        continue;
      }
      if (!value->IsNumber()) {
        args->ThrowTypeError("touch coordinates must be finite numbers");
        return false;
      }
      const double coordinate = value.As<v8::Number>()->Value();
      if (!std::isfinite(coordinate) ||
          std::abs(coordinate) > (std::numeric_limits<float>::max)()) {
        args->ThrowTypeError("touch coordinates must be finite float values");
        return false;
      }
      coordinates[i] = static_cast<float>(coordinate);
    }
  }

  if (!lynx_view_) {
    return false;
  }

  const auto& [x, y, client_x, client_y, page_x, page_y] = coordinates;
  lynx_view_->SendTouchEvent(name, tag, x, y, client_x, client_y, page_x,
                             page_y);
  return true;
}

// static
gin_helper::WrappableBase* LynxWindow::New(gin_helper::ErrorThrower thrower,
                                           gin::Arguments* args) {
  if (!Application::Get()->is_ready()) {
    thrower.ThrowError("Cannot create LynxWindow before app is ready");
    return nullptr;
  }

  if (args->Length() > 1) {
    args->ThrowError();
    return nullptr;
  }

  gin_helper::Dictionary options;
  if (!(args->Length() == 1 && args->GetNext(&options))) {
    options = gin::Dictionary::CreateEmpty(args->isolate());
  }

  std::string mode;
  if (options.Has("windowless_mode") &&
      (!options.Get("windowless_mode", &mode) ||
       (mode != "normal" && mode != "export"))) {
    thrower.ThrowTypeError("windowless_mode must be 'normal' or 'export'");
    return nullptr;
  }

  auto* window = new LynxWindow(args, options);
  if (mode == "export") {
    window->windowless_mode_ = WindowlessMode::kExport;
  }
  return window;
}

// static
void LynxWindow::BuildPrototype(v8::Isolate* isolate,
                                v8::Local<v8::FunctionTemplate> prototype) {
  prototype->SetClassName(gin::StringToV8(isolate, "LynxWindow"));
  gin_helper::ObjectTemplateBuilder(isolate, prototype->PrototypeTemplate())
      .SetMethod("loadFile", &LynxWindow::LoadFile)
      .SetMethod("loadURL", &LynxWindow::LoadUrl)
      .SetMethod("loadBundle", &LynxWindow::LoadBundle)
      .SetMethod("updateMetaData", &LynxWindow::UpdateMetaData)
      .SetMethod("setGlobalProps", &LynxWindow::SetGlobalProps)
      .SetMethod("sendGlobalEvent", &LynxWindow::SendGlobalEvent)
      .SetMethod("sendTouchEvent", &LynxWindow::SendTouchEvent);
}

// static
v8::Local<v8::Value> LynxWindow::From(v8::Isolate* isolate,
                                      NativeWindow* native_window) {
  auto* existing = TrackableObject::FromWrappedClass(isolate, native_window);
  if (existing) {
    return existing->GetWrapper();
  } else {
    return v8::Null(isolate);
  }
}
}  // namespace api

}  // namespace lynxtron

namespace {

using lynxtron::api::LynxWindow;

void Initialize(v8::Local<v8::Object> exports,
                v8::Local<v8::Value> unused,
                v8::Local<v8::Context> context,
                void* priv) {
  v8::Isolate* const isolate = lynxtron::JavascriptEnvironment::GetIsolate();
  gin_helper::Dictionary dict(isolate, exports);
  dict.Set("LynxWindow", gin_helper::CreateConstructor<LynxWindow>(
                             isolate, base::BindRepeating(&LynxWindow::New)));
}

}  // namespace

NODE_LINKED_BINDING_CONTEXT_AWARE(lynxtron_lynx_window, Initialize)
