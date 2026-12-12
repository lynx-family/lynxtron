// Copyright 2025 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_LYNX_VIEW_BUILDER_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_LYNX_VIEW_BUILDER_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "lynx/platform/embedder/public/capi/lynx_native_view_capi.h"

struct lynx_view_builder_t;

namespace lynx {
namespace pub {
class LynxView;
class LynxGenericResourceFetcher;
class LynxVSyncMonitor;
#if ENABLE_HEADLESS
class LynxWindowlessRenderer;
#endif
}  // namespace pub
}  // namespace lynx

namespace lynxtron {
namespace api {
class LynxWindow;
}
class LynxView;

struct LynxGroupPreference {
  std::string id = "-1";
  std::string name = "default_lynx_group";
  std::vector<std::string> preload_js_paths;
};

class LynxViewBuilder {
 public:
  LynxViewBuilder();
  ~LynxViewBuilder();

  LynxViewBuilder& SetScreenSize(float width, float height, float pixel_ratio);
  LynxViewBuilder& SetFrame(float x, float y, float width, float height);
  LynxViewBuilder& SetICUDataPath(const std::string& icu_data_path);
  LynxViewBuilder& SetParent(void* parent);
  LynxViewBuilder& SetLynxGroup(
      const std::optional<LynxGroupPreference>& preference);
  LynxViewBuilder& SetEnableSoftwareRendering(bool enable);
  LynxViewBuilder& SetGenericResourceFetcher(
      std::shared_ptr<lynx::pub::LynxGenericResourceFetcher> fetcher);
#if ENABLE_HEADLESS
  LynxViewBuilder& SetWindowlessRenderer(
      std::shared_ptr<lynx::pub::LynxWindowlessRenderer> renderer);
#endif

  LynxViewBuilder& SetLynxWindow(base::WeakPtr<api::LynxWindow> lynx_window);
  LynxViewBuilder& SetNodeIntegrationPreload(
      const std::vector<std::string>& preload);
  LynxViewBuilder& SetNativeViewCreator(const char* name,
                                        lynx_native_view_creator creator,
                                        void* opaque = nullptr);
  LynxViewBuilder& SetWebView2FixedRuntimePath(const char* path);
  LynxViewBuilder& SetTestbenchReplayUrl(const std::string& url);
  LynxViewBuilder& SetCustomVSyncMonitor(
      std::shared_ptr<lynx::pub::LynxVSyncMonitor> monitor);

  std::unique_ptr<LynxView> Build();

  LynxViewBuilder(const LynxViewBuilder&) = delete;
  LynxViewBuilder& operator=(const LynxViewBuilder&) = delete;

  lynx_view_builder_t* GetNativeBuilder() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  base::WeakPtr<api::LynxWindow> lynx_window_;
  std::vector<std::string> node_integration_preload_;
  bool testbench_replay_enabled_ = false;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_LYNX_VIEW_BUILDER_H_
