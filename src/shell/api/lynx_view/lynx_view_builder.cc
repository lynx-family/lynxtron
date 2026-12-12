// Copyright 2025 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/lynx_view_builder.h"

#include <memory>
#include <unordered_map>
#include <utility>

#include "base/base_paths.h"
#include "base/files/file_path.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "build/build_config.h"
#include "lynx/platform/embedder/public/lynx_group.h"
#include "lynx/platform/embedder/public/lynx_view.h"
#if ENABLE_HEADLESS
#include "lynx/platform/embedder/public/lynx_windowless_renderer.h"
#endif
#if BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)
#include "platform/embedder/http_service/lynx_http_service_impl.h"
#include "platform/embedder/public/capi/lynx_service_center_capi.h"
#endif
#include "shell/api/lynx_view/lynx_view.h"
#include "shell/api/lynx_view/lynx_view_impl.h"
#include "shell/api/lynx_view/module/lynx_bridge_module.h"
#include "shell/api/lynx_view/module/lynx_hybrid_monitor_module.h"
#include "shell/api/lynx_view/module/lynx_node_module.h"
#include "shell/api/lynx_view/module/lynx_set_module.h"
#include "shell/api/lynx_view/testbench_replay_controller.h"
#include "shell/lynx/resource_fetcher/lynx_generic_resource_fetcher_factory.h"

#if BUILDFLAG(IS_MAC)
#include "base/apple/foundation_util.h"
#endif

namespace lynxtron {

struct LynxViewBuilder::Impl {
  lynx::pub::LynxView::Builder builder;
  bool has_generic_resource_fetcher = false;
};

LynxViewBuilder::LynxViewBuilder() : impl_(std::make_unique<Impl>()) {}

LynxViewBuilder::~LynxViewBuilder() = default;

LynxViewBuilder& LynxViewBuilder::SetScreenSize(float width,
                                                float height,
                                                float pixel_ratio) {
  impl_->builder.SetScreenSize(width, height, pixel_ratio);
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetFrame(float x,
                                           float y,
                                           float width,
                                           float height) {
  impl_->builder.SetFrame(x, y, width, height);
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetICUDataPath(
    const std::string& icu_data_path) {
  impl_->builder.SetICUDataPath(icu_data_path);
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetLynxGroup(
    const std::optional<LynxGroupPreference>& preference) {
  if (!preference ||
      (preference->id == "-1" && preference->preload_js_paths.empty())) {
    return *this;
  }
  auto group =
      std::make_shared<lynx::pub::LynxGroup>(preference->name, preference->id);
  group->SetPreloadJSPaths(preference->preload_js_paths);
  impl_->builder.SetLynxGroup(std::move(group));
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetParent(void* parent) {
  impl_->builder.SetParent(parent);
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetEnableSoftwareRendering(bool enable) {
  impl_->builder.SetEnableSoftwareRendering(enable);
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetGenericResourceFetcher(
    std::shared_ptr<lynx::pub::LynxGenericResourceFetcher> fetcher) {
  impl_->builder.SetGenericResourceFetcher(fetcher);
  impl_->has_generic_resource_fetcher = true;
  return *this;
}

#if ENABLE_HEADLESS
LynxViewBuilder& LynxViewBuilder::SetWindowlessRenderer(
    std::shared_ptr<lynx::pub::LynxWindowlessRenderer> renderer) {
  impl_->builder.SetWindowlessRenderer(std::move(renderer));
  return *this;
}
#endif

LynxViewBuilder& LynxViewBuilder::SetLynxWindow(
    base::WeakPtr<api::LynxWindow> lynx_window) {
  lynx_window_ = lynx_window;
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetNodeIntegrationPreload(
    const std::vector<std::string>& preload) {
  node_integration_preload_ = preload;
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetNativeViewCreator(
    const char* name,
    lynx_native_view_creator creator,
    void* opaque) {
  if (!name || !*name) {
    LOG(ERROR) << "Invalid native view creator name: " << name;
    return *this;
  }
  lynx_view_builder_register_native_view(impl_->builder.Impl(), name, creator,
                                         opaque);
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetWebView2FixedRuntimePath(
    const char* path) {
  if (!path || !*path) {
    LOG(ERROR) << "Invalid webview2 fixed runtime path: " << path;
    return *this;
  }
#if BUILDFLAG(IS_WIN)
  impl_->builder.SetWebView2FixedRuntimePath(path);
#endif
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetTestbenchReplayUrl(
    const std::string& url) {
#if ENABLE_TESTBENCH_REPLAY
  testbench_replay_enabled_ = IsTestbenchReplayUrl(url);
#else
  (void)url;
#endif
  return *this;
}

LynxViewBuilder& LynxViewBuilder::SetCustomVSyncMonitor(
    std::shared_ptr<lynx::pub::LynxVSyncMonitor> monitor) {
  impl_->builder.SetCustomVSyncMonitor(std::move(monitor));
  return *this;
}

lynx_view_builder_t* LynxViewBuilder::GetNativeBuilder() const {
  return impl_->builder.Impl();
}

std::unique_ptr<LynxView> LynxViewBuilder::Build() {
  base::FilePath icu_data_path;
#if BUILDFLAG(IS_MAC)
  icu_data_path = base::apple::PathForFrameworkBundleResource("icudtl.dat");
#else
  base::FilePath dir_path;
  if (base::PathService::Get(base::DIR_MODULE, &dir_path)) {
    icu_data_path = dir_path.AppendASCII("icudtl.dat");
  }
#endif
  SetICUDataPath(icu_data_path.AsUTF8Unsafe());

#if BUILDFLAG(IS_MAC) || BUILDFLAG(IS_WIN)
  auto* service_center = lynx_service_get_center_instance();
  if (!lynx_service_get_service(service_center, kServiceTypeHttp)) {
    // The C API handler holds a weak reference to the service.
    static auto http_service =
        std::make_shared<lynx::embedder::LynxHttpServiceImpl>();
    http_service->InitIfNeeded();
    lynx_service_register_service(service_center, kServiceTypeHttp,
                                  http_service->Impl());
  }
#endif
  if (!impl_->has_generic_resource_fetcher) {
    SetGenericResourceFetcher(
        LynxGenericResourceFetcherFactory::Create(lynx_window_));
  }

  if (!node_integration_preload_.empty()) {
    RegisterLynxNodeModuleToLynxView(impl_->builder.Impl(),
                                     node_integration_preload_);
  }
  RegisterLynxBridgeModuleToLynxView(impl_->builder.Impl(), lynx_window_);

  RegisterLynxSetModuleToLynxView(impl_->builder.Impl());

  RegisterLynxHybridMonitorModuleToLynxView(impl_->builder.Impl(),
                                            lynx_window_);

#if ENABLE_TESTBENCH_REPLAY
  if (testbench_replay_enabled_) {
    RegisterTestbenchReplayDataModule(impl_->builder.Impl());
  }
#endif

  auto view_impl = std::make_unique<LynxViewImpl>();
#if ENABLE_TESTBENCH_REPLAY
  view_impl->SetLynxWindow(lynx_window_);
#endif
  view_impl->Initialize(impl_->builder.Build());
  return LynxView::Create(std::move(view_impl));
}
}  // namespace lynxtron
