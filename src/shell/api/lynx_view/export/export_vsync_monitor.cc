// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_vsync_monitor.h"

#include <utility>

namespace lynxtron {

ExportVSyncMonitor::ExportVSyncMonitor() : LynxVSyncMonitor(nullptr) {}

void ExportVSyncMonitor::RequestVSync(VSyncCallback callback) {
  std::lock_guard<std::mutex> lock(mutex_);
  pending_callback_ = std::move(callback);
}

bool ExportVSyncMonitor::OnVSync(int64_t frame_start_ns,
                                 int64_t frame_target_ns) {
  VSyncCallback callback;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    callback.swap(pending_callback_);
  }
  if (!callback) {
    return false;
  }
  callback(frame_start_ns, frame_target_ns);
  return true;
}

}  // namespace lynxtron
