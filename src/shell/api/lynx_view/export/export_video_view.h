// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_VIDEO_VIEW_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_VIDEO_VIEW_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>

#include "base/memory/weak_ptr.h"
#include "base/threading/sequence_bound.h"
#include "lynx/platform/embedder/public/lynx_native_view.h"
#include "shell/api/lynx_view/export/export_audio_input.h"

namespace lynxtron {

class ExportResourceFetcher;
class ExportVideoFrameFence;

class ExportVideoView final : public lynx::pub::LynxNativeView {
 public:
  ExportVideoView(base::WeakPtr<ExportVideoFrameFence> frame_fence,
                  std::weak_ptr<ExportResourceFetcher> resource_fetcher);
  ~ExportVideoView() override;

  void OnDestroy() override;
  void OnLayoutChanged(float left,
                       float top,
                       float width,
                       float height,
                       float pixel_ratio) override;
  void OnPropertiesChanged(const lynx::pub::LynxValue& attrs,
                           const lynx::pub::LynxValue& events) override;
  bool IsSurfaceEnabled() override;

  void PrepareFrame(bool collect_audio, ExportVideoViewPrepared done);
  void CancelFrame();
  bool OnCreate() override;

 private:
  struct DecodedFrame;
  class Decoder;
  enum class AlphaFit { kCover, kContain, kFill };

  void OnFrameDecoded(uint64_t revision,
                      std::optional<ExportAudioInput> audio_input,
                      ExportVideoViewPrepared done,
                      DecodedFrame frame);

  const base::WeakPtr<ExportVideoFrameFence> frame_fence_;
  const std::weak_ptr<ExportResourceFetcher> resource_fetcher_;
  std::string source_;
  std::optional<double> target_seconds_ = 0.0;
  AlphaFit alpha_fit_ = AlphaFit::kCover;
  int width_ = 0;
  int height_ = 0;
  uint64_t node_id_ = 0;
  uint64_t source_generation_ = 0;
  uint64_t revision_ = 0;
  float volume_ = 1.0f;
  bool muted_ = false;
  std::optional<uint64_t> presented_frame_;
  bool has_video_surface_ = false;
  base::SequenceBound<Decoder> decoder_;
  base::WeakPtrFactory<ExportVideoView> weak_factory_{this};
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_VIDEO_VIEW_H_
