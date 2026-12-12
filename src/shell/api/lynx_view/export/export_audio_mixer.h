// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_AUDIO_MIXER_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_AUDIO_MIXER_H_

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "shell/api/lynx_view/export/export_audio_input.h"

namespace lynxtron {

class ExportAudioDecoder;

// Counts samples per channel from the start of the exported composition.
inline int64_t ExportAudioFrameBoundary(int64_t frame, int fps) {
  return frame * kExportAudioSampleRate / fps;
}

class ExportAudioMixer {
 public:
  ExportAudioMixer();
  ~ExportAudioMixer();

  bool MixFrame(int frame_index,
                int fps,
                const ExportAudioInputs& inputs,
                std::vector<float>* pcm);

 private:
  struct Clip {
    explicit Clip(const ExportAudioInput& input);
    ~Clip();

    const ExportAudioInput source;
    bool was_silent = false;
    float last_gain = 0;
    std::optional<double> last_time;
    std::optional<int64_t> next_sample;
    std::unique_ptr<ExportAudioDecoder> decoder;
  };

  std::map<uint64_t, Clip> clips_;
  std::vector<float> scratch_;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_AUDIO_MIXER_H_
