// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_video_frame_fence.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "shell/api/lynx_view/export/export_video_view.h"

namespace lynxtron {

ExportVideoFrameFence::ExportVideoFrameFence() = default;

ExportVideoFrameFence::~ExportVideoFrameFence() {
  Cancel();
}

uint64_t ExportVideoFrameFence::Register(ExportVideoView* view) {
  views_.insert(view);
  return next_node_id_++;
}

void ExportVideoFrameFence::Unregister(ExportVideoView* view) {
  views_.erase(view);
  audio_inputs_.erase(view);
  if (pending_.erase(view)) {
    view->CancelFrame();
    if (pending_.empty()) {
      Finish(true);
    }
  }
}

void ExportVideoFrameFence::PrepareFrame(bool collect_audio,
                                         ExportVideoBatchPrepared done) {
  CHECK(done);
  CHECK(!done_);
  ++batch_;
  done_ = std::move(done);

  const auto views = views_;
  pending_ = views;
  if (pending_.empty()) {
    Finish(true);
    return;
  }

  timer_.Start(FROM_HERE, base::Seconds(5),
               base::BindOnce(
                   [](base::WeakPtr<ExportVideoFrameFence> fence) {
                     if (fence) {
                       LOG(ERROR)
                           << "Timed out waiting for export video surfaces";
                       fence->Finish(false);
                     }
                   },
                   weak_factory_.GetWeakPtr()));
  for (auto* view : views) {
    if (pending_.contains(view)) {
      view->PrepareFrame(
          collect_audio,
          base::BindOnce(&ExportVideoFrameFence::OnFramePrepared,
                         weak_factory_.GetWeakPtr(), batch_, view));
    }
  }
}

void ExportVideoFrameFence::Cancel() {
  timer_.Stop();
  done_.Reset();
  for (auto* view : pending_) {
    view->CancelFrame();
  }
  pending_.clear();
  audio_inputs_.clear();
}

void ExportVideoFrameFence::OnFramePrepared(
    uint64_t batch,
    ExportVideoView* view,
    bool success,
    std::optional<ExportAudioInput> audio_input) {
  if (batch != batch_ || !pending_.erase(view)) {
    return;
  }
  if (success && audio_input) {
    audio_inputs_.emplace(view, std::move(*audio_input));
  }
  if (!success || pending_.empty()) {
    Finish(success);
  }
}

void ExportVideoFrameFence::Finish(bool success) {
  timer_.Stop();
  for (auto* view : pending_) {
    view->CancelFrame();
  }
  pending_.clear();
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&ExportVideoFrameFence::Deliver,
                                weak_factory_.GetWeakPtr(), batch_, success));
}

void ExportVideoFrameFence::Deliver(uint64_t batch, bool success) {
  if (batch != batch_ || !done_) {
    return;
  }
  ExportAudioInputs audio_inputs;
  if (success) {
    // Keep snapshots removable until delivery in case a node unmounts.
    audio_inputs.reserve(audio_inputs_.size());
    for (auto& entry : audio_inputs_) {
      audio_inputs.push_back(std::move(entry.second));
    }
    std::ranges::sort(audio_inputs, {}, &ExportAudioInput::node_id);
  }
  audio_inputs_.clear();
  auto done = std::move(done_);
  std::move(done).Run(success, std::move(audio_inputs));
}

}  // namespace lynxtron
