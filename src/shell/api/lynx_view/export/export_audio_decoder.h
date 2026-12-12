// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_AUDIO_DECODER_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_AUDIO_DECODER_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "base/containers/span.h"

struct AVCodecContext;
struct AVFormatContext;
struct AVFrame;
struct AVPacket;
struct AVStream;
struct SwrContext;

namespace lynxtron {

// Decodes one source stream on the export encoding sequence.
class ExportAudioDecoder {
 public:
  ExportAudioDecoder(std::string source, int stream_index);
  ~ExportAudioDecoder();
  ExportAudioDecoder(const ExportAudioDecoder&) = delete;
  ExportAudioDecoder& operator=(const ExportAudioDecoder&) = delete;

  // Uses the container's timestamp origin (48 kHz), not the start of the audio
  // stream. Gaps and EOF fill with silence.
  bool Read(int64_t start_sample, base::span<float> interleaved);

 private:
  bool Open();
  void Close();
  bool Seek(int64_t sample);
  void ResetReadState();
  bool FillBlock();
  int ReceiveFrame();
  bool StartResampler();
  int Convert(const AVFrame* frame);

  const std::string source_;
  const int stream_index_;
  AVFormatContext* format_ = nullptr;
  AVStream* stream_ = nullptr;
  AVCodecContext* codec_ = nullptr;
  AVPacket* packet_ = nullptr;
  AVFrame* frame_ = nullptr;
  SwrContext* swr_ = nullptr;
  bool draining_ = false;
  bool eof_ = false;
  bool frame_ready_ = false;
  int resampler_input_rate_ = 0;
  int resampler_input_format_ = -1;
  int resampler_input_channels_ = 0;
  std::optional<int64_t> next_read_;
  std::optional<int64_t> next_input_pts_;
  int64_t next_output_sample_ = 0;
  int64_t block_start_ = 0;
  std::vector<float> block_;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_AUDIO_DECODER_H_
