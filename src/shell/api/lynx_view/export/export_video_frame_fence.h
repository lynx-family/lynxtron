// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_VIDEO_FRAME_FENCE_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_VIDEO_FRAME_FENCE_H_

#include <stdint.h>

#include <optional>

#include "base/containers/flat_map.h"
#include "base/containers/flat_set.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "shell/api/lynx_view/export/export_audio_input.h"

namespace lynxtron {

class ExportVideoView;

// Tracks video surface readiness for one capture at a time on UI.
class ExportVideoFrameFence {
 public:
  ExportVideoFrameFence();
  ~ExportVideoFrameFence();

  uint64_t Register(ExportVideoView* view);
  void Unregister(ExportVideoView* view);
  void PrepareFrame(bool collect_audio, ExportVideoBatchPrepared done);
  void Cancel();
  base::WeakPtr<ExportVideoFrameFence> GetWeakPtr() {
    return weak_factory_.GetWeakPtr();
  }

 private:
  void OnFramePrepared(uint64_t batch,
                       ExportVideoView* view,
                       bool success,
                       std::optional<ExportAudioInput> audio_input);
  void Finish(bool success);
  void Deliver(uint64_t batch, bool success);

  base::flat_set<ExportVideoView*> views_;
  base::flat_set<ExportVideoView*> pending_;
  base::flat_map<ExportVideoView*, ExportAudioInput> audio_inputs_;
  ExportVideoBatchPrepared done_;
  base::OneShotTimer timer_;
  uint64_t batch_ = 0;
  uint64_t next_node_id_ = 1;
  base::WeakPtrFactory<ExportVideoFrameFence> weak_factory_{this};
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_VIDEO_FRAME_FENCE_H_
