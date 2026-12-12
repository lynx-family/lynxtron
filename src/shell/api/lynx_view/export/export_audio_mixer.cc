// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_audio_mixer.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "base/logging.h"
#include "base/numerics/checked_math.h"
#include "base/numerics/safe_conversions.h"
#include "shell/api/lynx_view/export/export_audio_decoder.h"

namespace lynxtron {

ExportAudioMixer::Clip::Clip(const ExportAudioInput& input) : source(input) {}
ExportAudioMixer::Clip::~Clip() = default;
ExportAudioMixer::ExportAudioMixer() = default;
ExportAudioMixer::~ExportAudioMixer() = default;

bool ExportAudioMixer::MixFrame(int frame_index,
                                int fps,
                                const ExportAudioInputs& inputs,
                                std::vector<float>* pcm) {
  const int64_t count =
      ExportAudioFrameBoundary(int64_t{frame_index} + 1, fps) -
      ExportAudioFrameBoundary(frame_index, fps);
  pcm->assign(count * kExportAudioChannels, 0.0f);
  scratch_.resize(pcm->size());
  std::set<uint64_t> active;
  for (const auto& input : inputs) {
    active.insert(input.node_id);
    auto existing = clips_.find(input.node_id);
    if (existing != clips_.end()) {
      const auto& source = existing->second.source;
      if (source.source_generation != input.source_generation ||
          source.resolved_source != input.resolved_source ||
          source.audio_stream_index != input.audio_stream_index ||
          source.source_origin_sample != input.source_origin_sample) {
        clips_.erase(existing);
      }
    }
    auto& clip = clips_.try_emplace(input.node_id, input).first->second;
    const float gain = input.muted ? 0.0f : input.volume;
    // A clip can become audible at its in-point after parking there in silence.
    const bool parked = (gain == 0 || !clip.was_silent) &&
                        clip.last_time == input.source_time_seconds;
    clip.last_time = input.source_time_seconds;
    clip.was_silent = gain == 0;
    if (input.muted || parked) {
      clip.next_sample.reset();
      clip.last_gain = 0;
      continue;
    }
    if (count == 0) {
      continue;
    }

    const double offset =
        std::round(input.source_time_seconds * kExportAudioSampleRate);
    int64_t sample = 0;
    if (!base::IsValueInRangeForNumericType<int64_t>(offset) ||
        !base::CheckAdd(input.source_origin_sample,
                        static_cast<int64_t>(offset))
             .AssignIfValid(&sample)) {
      LOG(ERROR) << "Export audio source position is out of range at frame "
                 << frame_index;
      return false;
    }
    int64_t delta = 0;
    const bool continuous =
        clip.next_sample &&
        base::CheckSub(sample, *clip.next_sample).AssignIfValid(&delta) &&
        delta >= -1 && delta <= 1;
    if (continuous) {
      // Keep reading sequentially through frame-boundary rounding.
      sample = *clip.next_sample;
    }
    int64_t next = 0;
    if (!base::CheckAdd(sample, count).AssignIfValid(&next)) {
      return false;
    }
    const float start_gain = continuous ? clip.last_gain : gain;
    clip.next_sample = next;
    clip.last_gain = gain;
    if (start_gain == 0 && gain == 0) {
      continue;
    }
    if (!clip.decoder) {
      clip.decoder = std::make_unique<ExportAudioDecoder>(
          input.resolved_source, input.audio_stream_index);
    }
    if (!clip.decoder->Read(sample, base::span(scratch_))) {
      LOG(ERROR) << "Export could not read audio for node " << input.node_id
                 << " at output frame " << frame_index;
      return false;
    }
    for (int64_t i = 0; i < count; ++i) {
      const float sample_gain =
          count == 1 ? gain
                     : std::lerp(start_gain, gain,
                                 static_cast<float>(i) / (count - 1));
      for (int channel = 0; channel < kExportAudioChannels; ++channel) {
        const size_t index = i * kExportAudioChannels + channel;
        (*pcm)[index] += scratch_[index] * sample_gain;
      }
    }
  }
  std::erase_if(clips_, [&active](const auto& entry) {
    return !active.contains(entry.first);
  });
  for (float& sample : *pcm) {
    sample = std::clamp(sample, -1.0f, 1.0f);
  }
  return true;
}

}  // namespace lynxtron
