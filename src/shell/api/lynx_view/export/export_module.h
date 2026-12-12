// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_MODULE_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_MODULE_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "lynx/platform/embedder/public/lynx_extension_module.h"

namespace lynxtron {

struct ViewExporterHandlers {
  base::RepeatingCallback<void(std::string seq, std::string video_times_json)>
      ack;
  base::RepeatingCallback<void(double duration_seconds)> metadata;
  base::RepeatingCallback<void(std::string channel, std::string json)> report;
};

class ExportModule final : public lynx::pub::LynxExtensionModule {
 public:
  explicit ExportModule(std::weak_ptr<const ViewExporterHandlers> handlers);
  static lynx_extension_module_t* Create(void* opaque);

 private:
  void OnRuntimeReady(Napi::Env env,
                      Napi::Value lynx,
                      const char* url) override;

  std::weak_ptr<const ViewExporterHandlers> handlers_;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_MODULE_H_
