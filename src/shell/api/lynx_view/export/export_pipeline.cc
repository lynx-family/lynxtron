// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_pipeline.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "base/values.h"
#include "shell/api/lynx_view/export/export_media_writer.h"
#include "shell/api/lynx_view/export/export_vsync_monitor.h"
#include "shell/api/lynx_view/export/export_windowless_renderer.h"
#include "shell/api/lynx_view/lynx_update_meta.h"
#include "shell/api/lynx_view/lynx_view.h"
#include "shell/common/global_thread.h"
#include "shell/ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/size.h"

namespace lynxtron {
namespace {

constexpr int64_t kNanosecondsPerSecond = std::nano::den;

int64_t VideoTimestampNs(int frame_index, int fps) {
  return frame_index * kNanosecondsPerSecond / fps;
}

bool WritePng(const base::FilePath& path,
              int width,
              int height,
              ExportReadbackBuffer rgba) {
  constexpr int kBytesPerPixel = 4;
  if (!rgba || width <= 0 || height <= 0 ||
      width > std::numeric_limits<int>::max() / kBytesPerPixel ||
      rgba->size() % height != 0 ||
      rgba->size() / height != static_cast<size_t>(width) * kBytesPerPixel) {
    return false;
  }
  std::vector<uint8_t> encoded;
  return gfx::PNGCodec::Encode(rgba->data(), gfx::PNGCodec::FORMAT_RGBA,
                               gfx::Size(width, height), width * kBytesPerPixel,
                               /*discard_transparency=*/false, {}, &encoded) &&
         base::WriteFile(path, encoded);
}

}  // namespace

ExportPipeline::ExportPipeline(LynxView* view,
                               std::weak_ptr<ExportWindowlessRenderer> renderer,
                               std::weak_ptr<ExportVSyncMonitor> vsync_monitor,
                               Options options,
                               int64_t next_video_tick_ns,
                               PrepareVideoFramesCallback prepare_video_frames,
                               CompletionCallback on_complete)
    : view_(view),
      renderer_(std::move(renderer)),
      vsync_monitor_(std::move(vsync_monitor)),
      options_(std::move(options)),
      prepare_video_frames_(std::move(prepare_video_frames)),
      on_complete_(std::move(on_complete)),
      next_video_tick_ns_(next_video_tick_ns) {}

ExportPipeline::~ExportPipeline() = default;

void ExportPipeline::Start() {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  auto renderer = renderer_.lock();
  if (!renderer) {
    Finish(Result::kCancelled);
    return;
  }
  export_start_ns_ = std::max(renderer->GetFrameTimeNs(), next_video_tick_ns_);
  if (options_.mode == Mode::kPicture) {
    if (options_.output_path.empty()) {
      Finish(Result::kRejected);
      return;
    }
    pending_frame_seq_ = base::Uuid::GenerateRandomV4().AsLowercaseString();
    GetUIThreadTaskRunner()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(
            [](base::WeakPtr<ExportPipeline> pipeline) {
              if (pipeline && (!pipeline->pending_frame_seq_.empty() ||
                               pipeline->pending_tick_ns_)) {
                LOG(ERROR) << "Timed out waiting for export picture readiness";
                pipeline->Finish(Result::kFailed);
              }
            },
            weak_factory_.GetWeakPtr()),
        base::Seconds(5));
    base::Value::Dict props;
    props.Set("__frame_id", 0);
    props.Set("seq", pending_frame_seq_);
    auto json = base::WriteJson(props);
    if (!json) {
      LOG(ERROR) << "Failed to serialize export picture GlobalProps";
      Finish(Result::kFailed);
      return;
    }
    auto meta = std::make_shared<LynxUpdateMeta>();
    meta->SetGlobalProps(std::move(*json));
    renderer->SetExportFrameTimeNs(export_start_ns_);
    view_->UpdateData(std::move(meta));
    return;
  }

  if (options_.output_path.empty() || options_.fps <= 0 ||
      options_.fps > kNanosecondsPerSecond || options_.frame_count <= 0) {
    Finish(Result::kRejected);
    return;
  }
  video_writer_.emplace(
      base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskShutdownBehavior::BLOCK_SHUTDOWN}),
      options_.output_path, options_.fps, options_.frame_count);
  CaptureNextFrame();
}

void ExportPipeline::Cancel() {
  Finish(Result::kCancelled);
}

void ExportPipeline::CaptureNextFrame() {
  auto renderer = renderer_.lock();
  if (!renderer) {
    Finish(Result::kCancelled);
    return;
  }
  const int64_t timestamp_ns = VideoTimestampNs(frame_index_, options_.fps);
  const double page_time_seconds =
      options_.start_seconds +
      static_cast<double>(timestamp_ns) / kNanosecondsPerSecond;
  pending_frame_seq_ = base::Uuid::GenerateRandomV4().AsLowercaseString();
  video_frame_timer_.Start(
      FROM_HERE, base::Seconds(5),
      base::BindOnce(
          [](base::WeakPtr<ExportPipeline> pipeline) {
            if (pipeline) {
              LOG(ERROR) << "Timed out waiting for export video frame "
                         << pipeline->frame_index_ << " acknowledgment";
              pipeline->Finish(Result::kFailed);
            }
          },
          weak_factory_.GetWeakPtr()));
  base::Value::Dict props;
  props.Set("time", page_time_seconds);
  props.Set("__frame_id", frame_index_);
  props.Set("seq", pending_frame_seq_);
  auto json = base::WriteJson(props);
  if (!json) {
    LOG(ERROR) << "Failed to serialize export video frame GlobalProps";
    Finish(Result::kFailed);
    return;
  }
  auto meta = std::make_shared<LynxUpdateMeta>();
  meta->SetGlobalProps(std::move(*json));
  renderer->SetExportFrameTimeNs(export_start_ns_ + timestamp_ns);
  view_->UpdateData(std::move(meta));
}

void ExportPipeline::OnTickComplete(int64_t frame_start_ns) {
  if (pending_tick_ns_ == frame_start_ns) {
    CaptureFrame();
  }
}

void ExportPipeline::OnFrameAcknowledged(const std::string& seq) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  if (seq.empty() || pending_frame_seq_ != seq) {
    return;
  }
  pending_frame_seq_.clear();
  if (options_.mode == Mode::kVideo) {
    video_frame_timer_.Stop();
    const int64_t frame_start_ns =
        export_start_ns_ + VideoTimestampNs(frame_index_, options_.fps);
    const int64_t frame_target_ns =
        export_start_ns_ + VideoTimestampNs(frame_index_ + 1, options_.fps);
    StartFrameTick(frame_start_ns, frame_target_ns);
    return;
  }

  constexpr int64_t kPictureFrameIntervalNs = kNanosecondsPerSecond / 60;
  StartFrameTick(export_start_ns_, export_start_ns_ + kPictureFrameIntervalNs);
}

void ExportPipeline::StartFrameTick(int64_t frame_start_ns,
                                    int64_t frame_target_ns) {
  auto vsync_monitor = vsync_monitor_.lock();
  if (!vsync_monitor) {
    Finish(Result::kCancelled);
    return;
  }

  pending_tick_ns_ = frame_start_ns;
  const bool dispatched =
      vsync_monitor->OnVSync(frame_start_ns, frame_target_ns);
  next_video_tick_ns_ = frame_target_ns;
  if (!dispatched) {
    CaptureFrame();
    return;
  }

  if (options_.mode == Mode::kVideo) {
    video_frame_timer_.Start(
        FROM_HERE, base::Seconds(5),
        base::BindOnce(
            [](base::WeakPtr<ExportPipeline> pipeline) {
              if (pipeline) {
                LOG(ERROR) << "Timed out waiting for the export video frame "
                           << pipeline->frame_index_ << " VSync tick";
                pipeline->Finish(Result::kFailed);
              }
            },
            weak_factory_.GetWeakPtr()));
  }
}

void ExportPipeline::CaptureFrame() {
  pending_tick_ns_.reset();
  video_frame_timer_.Stop();
  prepare_video_frames_.Run(
      options_.mode == Mode::kVideo && options_.with_audio,
      base::BindOnce(&ExportPipeline::OnVideoFramesPrepared,
                     weak_factory_.GetWeakPtr()));
}

void ExportPipeline::OnVideoFramesPrepared(bool success,
                                           ExportAudioInputs audio_inputs) {
  if (!success) {
    Finish(Result::kFailed);
    return;
  }
  auto renderer = renderer_.lock();
  if (!renderer) {
    Finish(Result::kCancelled);
    return;
  }
  renderer->CaptureFrame(base::BindOnce(&ExportPipeline::OnFrameCaptured,
                                        weak_factory_.GetWeakPtr(),
                                        std::move(audio_inputs)));
}

void ExportPipeline::OnFrameCaptured(ExportAudioInputs audio_inputs,
                                     lynx_windowless_draw_result_e result,
                                     int width,
                                     int height,
                                     ExportReadbackBuffer rgba) {
  if (result != kLynxWindowlessDrawSubmitted) {
    Finish(result == kLynxWindowlessDrawCancelled ? Result::kCancelled
                                                  : Result::kFailed);
    return;
  }

  auto weak_this = weak_factory_.GetWeakPtr();
  if (options_.mode == Mode::kPicture) {
    if (!base::ThreadPool::PostTaskAndReplyWithResult(
            FROM_HERE, {base::MayBlock()},
            base::BindOnce(&WritePng, options_.output_path, width, height,
                           std::move(rgba)),
            base::BindOnce(&ExportPipeline::OnOutputWritten, weak_this))) {
      Finish(Result::kFailed);
    }
    return;
  }

  video_writer_.AsyncCall(&ExportMediaWriter::WriteFrame)
      .WithArgs(frame_index_, VideoTimestampNs(frame_index_, options_.fps),
                width, height, std::move(rgba), std::move(audio_inputs))
      .Then(base::BindOnce(&ExportPipeline::OnVideoFrameWritten, weak_this));
}

void ExportPipeline::OnVideoFrameWritten(bool success) {
  if (!success) {
    Finish(Result::kFailed);
    return;
  }
  if (++frame_index_ == options_.frame_count) {
    video_writer_.AsyncCall(&ExportMediaWriter::Finish)
        .Then(base::BindOnce(&ExportPipeline::OnOutputWritten,
                             weak_factory_.GetWeakPtr()));
    return;
  }
  CaptureNextFrame();
}

void ExportPipeline::OnOutputWritten(bool success) {
  Finish(success ? Result::kSuccess : Result::kFailed);
}

void ExportPipeline::Finish(Result result) {
  if (auto renderer = renderer_.lock()) {
    renderer->ClearExportFrameTime();
  }
  // Completion releases this pipeline.
  std::move(on_complete_).Run(result);
}

}  // namespace lynxtron
