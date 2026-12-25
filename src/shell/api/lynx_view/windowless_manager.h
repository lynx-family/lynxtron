// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_WINDOWLESS_MANAGER_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_WINDOWLESS_MANAGER_H_

#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "base/functional/callback.h"

struct lynx_view_builder_t;

namespace gfx {
class Size;
}

namespace gin_helper {
class Dictionary;
}  // namespace gin_helper

namespace lynx::pub {
class LynxGenericResourceFetcher;
class LynxVSyncMonitor;
class LynxWindowlessRenderer;
}  // namespace lynx::pub

namespace lynxtron {

class LynxView;

enum class WindowlessMode { kNormal, kExport };

class WindowlessManager {
 public:
  using ExportCompletionCallback =
      base::RepeatingCallback<void(const std::string& output_path,
                                   const std::string& error)>;

  virtual ~WindowlessManager() = default;
  virtual std::shared_ptr<lynx::pub::LynxWindowlessRenderer> renderer()
      const = 0;

  static std::unique_ptr<WindowlessManager> CreateWindowlessManager(
      WindowlessMode mode);

  virtual std::shared_ptr<lynx::pub::LynxVSyncMonitor> vsync_monitor() const {
    return nullptr;
  }

  virtual void RegisterNativeModules(lynx_view_builder_t*) {}
  virtual void OnLynxViewCreated(LynxView*) {}
  virtual std::shared_ptr<lynx::pub::LynxGenericResourceFetcher>
  resource_fetcher() const {
    return nullptr;
  }
  virtual void OnFirstScreen() {}
  virtual bool OnTemplateLoad(const gin_helper::Dictionary&,
                              const gfx::Size&,
                              std::string&) {
    return true;
  }
  virtual void OnReceivedError(int, std::string_view) {}

  void SetExportCompletionCallback(ExportCompletionCallback callback) {
    export_completion_callback_ = std::move(callback);
  }

  virtual void OnDestroy() {}

 protected:
  ExportCompletionCallback export_completion_callback_;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_WINDOWLESS_MANAGER_H_
