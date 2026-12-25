// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_PIPELINE_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_PIPELINE_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/threading/sequence_bound.h"
#include "base/timer/timer.h"
#include "lynx/platform/embedder/public/lynx_windowless_renderer.h"
#include "shell/api/lynx_view/export/export_audio_input.h"
#include "shell/api/lynx_view/export/export_readback_buffer_pool.h"

namespace lynxtron {

class ExportMediaWriter;
class ExportVSyncMonitor;
class ExportWindowlessRenderer;
class LynxView;

// Runs one export on UI using the manager's view, renderer and monitor.
class ExportPipeline {
 public:
  enum class Mode { kPicture, kVideo };
  enum class Result { kSuccess, kRejected, kFailed, kCancelled };
  using CompletionCallback = base::OnceCallback<void(Result)>;
  using PrepareVideoFramesCallback =
      base::RepeatingCallback<void(bool, ExportVideoBatchPrepared)>;

  struct Options {
    Mode mode = Mode::kPicture;
    base::FilePath output_path;
    int fps = 0;
    int frame_count = 0;
    double start_seconds = 0;
    bool with_audio = true;
  };

  ExportPipeline(LynxView* view,
                 std::weak_ptr<ExportWindowlessRenderer> renderer,
                 std::weak_ptr<ExportVSyncMonitor> vsync_monitor,
                 Options options,
                 int64_t next_video_tick_ns,
                 PrepareVideoFramesCallback prepare_video_frames,
                 CompletionCallback on_complete);
  ~ExportPipeline();

  int64_t next_video_tick_ns() const { return next_video_tick_ns_; }

  void Start();
  void Cancel();
  void OnTickComplete(int64_t frame_start_ns);
  void OnFrameAcknowledged(const std::string& seq);

 private:
  void CaptureNextFrame();
  void CaptureFrame();
  void OnFrameCaptured(ExportAudioInputs audio_inputs,
                       lynx_windowless_draw_result_e result,
                       int width,
                       int height,
                       ExportReadbackBuffer rgba);
  void OnOutputWritten(bool success);
  void Finish(Result result);
  void StartFrameTick(int64_t frame_start_ns, int64_t frame_target_ns);
  void OnVideoFrameWritten(bool success);
  void OnVideoFramesPrepared(bool success, ExportAudioInputs audio_inputs);

  const raw_ptr<LynxView> view_;
  const std::weak_ptr<ExportWindowlessRenderer> renderer_;
  const std::weak_ptr<ExportVSyncMonitor> vsync_monitor_;
  Options options_;
  PrepareVideoFramesCallback prepare_video_frames_;
  CompletionCallback on_complete_;
  int64_t next_video_tick_ns_;
  int64_t export_start_ns_ = 0;
  int frame_index_ = 0;
  std::optional<int64_t> pending_tick_ns_;
  std::string pending_frame_seq_;
  base::OneShotTimer video_frame_timer_;
  base::SequenceBound<ExportMediaWriter> video_writer_;
  base::WeakPtrFactory<ExportPipeline> weak_factory_{this};
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_PIPELINE_H_
