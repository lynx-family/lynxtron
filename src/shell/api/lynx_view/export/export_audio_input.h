// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_AUDIO_INPUT_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_AUDIO_INPUT_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback_forward.h"

namespace base {
class ScopedTempDir;
}

namespace lynxtron {

inline constexpr int kExportAudioSampleRate = 48000;
inline constexpr int kExportAudioChannels = 2;

// Audio state from the same request that prepared the media node.
struct ExportAudioInput {
  uint64_t node_id = 0;
  uint64_t source_generation = 0;
  std::string resolved_source;
  // Keeps an extracted video available to the audio decoder.
  std::shared_ptr<const base::ScopedTempDir> source_directory;
  double source_time_seconds = 0;
  // Zero point of the video clock, or the audio clock for audio-only sources.
  // Measured in 1/kExportAudioSampleRate units.
  int64_t source_origin_sample = 0;
  int audio_stream_index = -1;
  float volume = 1.0f;
  bool muted = false;
};

using ExportAudioInputs = std::vector<ExportAudioInput>;
using ExportVideoViewPrepared =
    base::OnceCallback<void(bool, std::optional<ExportAudioInput>)>;
using ExportVideoBatchPrepared =
    base::OnceCallback<void(bool, ExportAudioInputs)>;

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_AUDIO_INPUT_H_
