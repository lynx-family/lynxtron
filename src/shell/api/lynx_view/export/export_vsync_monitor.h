// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_VSYNC_MONITOR_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_VSYNC_MONITOR_H_

#include <cstdint>
#include <functional>
#include <mutex>

#include "lynx/platform/embedder/public/lynx_vsync_monitor.h"

namespace lynxtron {

class ExportVSyncMonitor final : public lynx::pub::LynxVSyncMonitor {
 public:
  ExportVSyncMonitor();

  // Returns false if the view has not requested a tick.
  bool OnVSync(int64_t frame_start_ns, int64_t frame_target_ns);

 private:
  using VSyncCallback = std::function<void(int64_t, int64_t)>;
  void RequestVSync(VSyncCallback callback) override;

  std::mutex mutex_;
  // The SDK coalesces this view's requests into one host callback.
  VSyncCallback pending_callback_;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_VSYNC_MONITOR_H_
