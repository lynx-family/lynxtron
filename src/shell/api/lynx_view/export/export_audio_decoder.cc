// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_audio_decoder.h"

#include <algorithm>
#include <utility>

#include "base/logging.h"
#include "base/numerics/checked_math.h"
#include "shell/api/lynx_view/export/export_audio_input.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/mathematics.h>
#include <libswresample/swresample.h>
}

namespace lynxtron {
namespace {

constexpr AVRational kSampleTimeBase{1, kExportAudioSampleRate};
constexpr int kSeekPreroll = kExportAudioSampleRate / 10;

int ChannelCount(const AVFrame* frame) {
#if LIBAVUTIL_VERSION_MAJOR >= 57
  return frame->ch_layout.nb_channels;
#else
  return frame->channels;
#endif
}

}  // namespace

ExportAudioDecoder::ExportAudioDecoder(std::string source, int stream_index)
    : source_(std::move(source)), stream_index_(stream_index) {}

ExportAudioDecoder::~ExportAudioDecoder() {
  Close();
}

bool ExportAudioDecoder::Open() {
  AVDictionary* options = nullptr;
  av_dict_set(&options, "protocol_whitelist", "file", 0);
  const int opened =
      avformat_open_input(&format_, source_.c_str(), nullptr, &options);
  av_dict_free(&options);
  if (opened < 0 || avformat_find_stream_info(format_, nullptr) < 0 ||
      stream_index_ < 0 ||
      static_cast<unsigned>(stream_index_) >= format_->nb_streams) {
    return false;
  }
  stream_ = format_->streams[stream_index_];
  if (stream_->codecpar->codec_type != AVMEDIA_TYPE_AUDIO ||
      stream_->time_base.num <= 0 || stream_->time_base.den <= 0) {
    return false;
  }
  auto* decoder = avcodec_find_decoder(stream_->codecpar->codec_id);
  if (!decoder) {
    return false;
  }
  codec_ = avcodec_alloc_context3(decoder);
  packet_ = av_packet_alloc();
  frame_ = av_frame_alloc();
  if (!codec_ || !packet_ || !frame_ ||
      avcodec_parameters_to_context(codec_, stream_->codecpar) < 0) {
    return false;
  }
  codec_->pkt_timebase = stream_->time_base;
  return avcodec_open2(codec_, decoder, nullptr) >= 0;
}

void ExportAudioDecoder::ResetReadState() {
  swr_free(&swr_);
  if (frame_) {
    av_frame_unref(frame_);
  }
  if (packet_) {
    av_packet_unref(packet_);
  }
  draining_ = false;
  eof_ = false;
  frame_ready_ = false;
  next_input_pts_.reset();
  next_read_.reset();
  block_.clear();
}

void ExportAudioDecoder::Close() {
  ResetReadState();
  av_frame_free(&frame_);
  av_packet_free(&packet_);
  avcodec_free_context(&codec_);
  avformat_close_input(&format_);
  stream_ = nullptr;
}

bool ExportAudioDecoder::Seek(int64_t sample) {
  // Leave room for codec priming. Keep signed timestamps, including when the
  // audio stream starts before the video or after the requested position.
  const int64_t landing =
      base::CheckSub(sample, kSeekPreroll).ValueOrDefault(sample);
  const int64_t timestamp =
      av_rescale_q(landing, kSampleTimeBase, stream_->time_base);
  if (av_seek_frame(format_, stream_index_, timestamp, AVSEEK_FLAG_BACKWARD) <
      0) {
    // A demuxer may reject a seek before the first audio packet or after EOF.
    // A fresh open gives us the correct interval through sequential decoding.
    Close();
    return Open();
  }
  avcodec_flush_buffers(codec_);
  ResetReadState();
  return true;
}

int ExportAudioDecoder::ReceiveFrame() {
  for (;;) {
    int result = avcodec_receive_frame(codec_, frame_);
    if (result != AVERROR(EAGAIN)) {
      return result;
    }
    if (draining_) {
      return AVERROR_INVALIDDATA;
    }
    do {
      av_packet_unref(packet_);
      result = av_read_frame(format_, packet_);
    } while (result >= 0 && packet_->stream_index != stream_index_);
    if (result == AVERROR_EOF) {
      draining_ = true;
      result = avcodec_send_packet(codec_, nullptr);
    } else if (result >= 0) {
      result = avcodec_send_packet(codec_, packet_);
      av_packet_unref(packet_);
    }
    if (result < 0) {
      return result;
    }
  }
}

bool ExportAudioDecoder::StartResampler() {
  const auto format = static_cast<AVSampleFormat>(frame_->format);
  const int channels = ChannelCount(frame_);
  if (channels <= 0) {
    return false;
  }
#if LIBAVUTIL_VERSION_MAJOR >= 57 && LIBSWRESAMPLE_VERSION_MAJOR >= 4
  AVChannelLayout input_layout{};
  if (frame_->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) {
    av_channel_layout_default(&input_layout, channels);
  } else if (av_channel_layout_copy(&input_layout, &frame_->ch_layout) < 0) {
    return false;
  }
  AVChannelLayout output_layout = AV_CHANNEL_LAYOUT_STEREO;
  const int result = swr_alloc_set_opts2(
      &swr_, &output_layout, AV_SAMPLE_FMT_FLT, kExportAudioSampleRate,
      &input_layout, format, frame_->sample_rate, 0, nullptr);
  av_channel_layout_uninit(&input_layout);
  if (result < 0) {
    return false;
  }
#else
  const int64_t input_layout = frame_->channel_layout
                                   ? frame_->channel_layout
                                   : av_get_default_channel_layout(channels);
  swr_ = swr_alloc_set_opts(nullptr, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_FLT,
                            kExportAudioSampleRate, input_layout, format,
                            frame_->sample_rate, 0, nullptr);
#endif
  if (!swr_ || swr_init(swr_) < 0) {
    return false;
  }
  resampler_input_rate_ = frame_->sample_rate;
  resampler_input_format_ = frame_->format;
  resampler_input_channels_ = channels;
  return true;
}

int ExportAudioDecoder::Convert(const AVFrame* frame) {
  const int capacity = swr_get_out_samples(swr_, frame ? frame->nb_samples : 0);
  if (capacity <= 0) {
    return capacity;
  }
  block_.resize(static_cast<size_t>(capacity) * kExportAudioChannels);
  uint8_t* output = reinterpret_cast<uint8_t*>(block_.data());
  const int result = swr_convert(
      swr_, &output, capacity,
      frame ? const_cast<const uint8_t**>(frame->extended_data) : nullptr,
      frame ? frame->nb_samples : 0);
  if (result < 0) {
    return result;
  }
  block_.resize(static_cast<size_t>(result) * kExportAudioChannels);
  block_start_ = next_output_sample_;
  if (!base::CheckAdd(next_output_sample_, result)
           .AssignIfValid(&next_output_sample_)) {
    return AVERROR_INVALIDDATA;
  }
  return result;
}

bool ExportAudioDecoder::FillBlock() {
  block_.clear();
  while (!eof_) {
    if (!frame_ready_) {
      const int result = ReceiveFrame();
      if (result == AVERROR_EOF) {
        const int tail = swr_ ? Convert(nullptr) : 0;
        eof_ = tail == 0;
        return tail >= 0;
      }
      if (result < 0) {
        LOG(ERROR) << "Export audio decode error: " << result;
        return false;
      }
      frame_ready_ = true;
    }
    if (frame_->sample_rate <= 0 || frame_->nb_samples <= 0) {
      return false;
    }
    const int64_t pts = frame_->best_effort_timestamp;
    if (pts == AV_NOPTS_VALUE && !next_input_pts_) {
      LOG(ERROR) << "Export audio has no timestamp to align with video";
      return false;
    }
    const int64_t sample =
        pts == AV_NOPTS_VALUE
            ? *next_input_pts_
            : av_rescale_q(pts, stream_->time_base, kSampleTimeBase);
    if (sample == AV_NOPTS_VALUE) {
      return false;
    }
    const int64_t tolerance = std::max<int64_t>(
        1, av_rescale_q(1, stream_->time_base, kSampleTimeBase));
    int64_t delta = 0;
    const bool discontinuity =
        next_input_pts_ &&
        (!base::CheckSub(sample, *next_input_pts_).AssignIfValid(&delta) ||
         delta < -tolerance || delta > tolerance);
    const bool format_changed =
        frame_->sample_rate != resampler_input_rate_ ||
        frame_->format != resampler_input_format_ ||
        ChannelCount(frame_) != resampler_input_channels_;
    if (swr_ && (discontinuity || format_changed)) {
      // Return any delayed samples from the old run before anchoring the new
      // one. Keep the decoded frame pending so a gap remains on the timeline.
      const int tail = Convert(nullptr);
      if (tail != 0) {
        return tail > 0;
      }
      swr_free(&swr_);
    }
    if (!swr_) {
      if (!StartResampler()) {
        return false;
      }
      next_output_sample_ = sample;
    }
    const int64_t duration =
        av_rescale_q(frame_->nb_samples, AVRational{1, frame_->sample_rate},
                     kSampleTimeBase);
    int64_t next_input = 0;
    if (!base::CheckAdd(sample, duration).AssignIfValid(&next_input)) {
      return false;
    }
    next_input_pts_ = next_input;
    const int count = Convert(frame_);
    av_frame_unref(frame_);
    frame_ready_ = false;
    if (count != 0) {
      return count > 0;
    }
  }
  return true;
}

bool ExportAudioDecoder::Read(int64_t start_sample,
                              base::span<float> interleaved) {
  const bool first_read = !format_;
  if (first_read && !Open()) {
    return false;
  }
  // Avoid seeking over priming when the requested span starts near or before
  // the first audio packet. With no start timestamp, decode from the start.
  if (first_read) {
    if (stream_->start_time != AV_NOPTS_VALUE) {
      const int64_t first = av_rescale_q(stream_->start_time,
                                         stream_->time_base, kSampleTimeBase);
      const int64_t seek_threshold =
          base::CheckAdd(first, kSeekPreroll).ValueOrDefault(first);
      if (start_sample > seek_threshold && !Seek(start_sample)) {
        return false;
      }
    }
  } else if (next_read_ != start_sample && !Seek(start_sample)) {
    return false;
  }

  int64_t end_sample = 0;
  const int64_t requested = interleaved.size() / kExportAudioChannels;
  if (!base::CheckAdd(start_sample, requested).AssignIfValid(&end_sample)) {
    return false;
  }
  std::ranges::fill(interleaved, 0.0f);
  int64_t cursor = start_sample;
  while (cursor < end_sample) {
    const int64_t block_count = block_.size() / kExportAudioChannels;
    const int64_t block_end = block_start_ + block_count;
    if (!block_count || block_end <= cursor) {
      if (!FillBlock()) {
        return false;
      }
      if (block_.empty()) {
        break;
      }
      continue;
    }
    cursor = std::max(cursor, block_start_);
    if (cursor >= end_sample) {
      break;
    }
    const int64_t last = std::min(end_sample, block_end);
    std::copy_n(
        block_.data() + (cursor - block_start_) * kExportAudioChannels,
        (last - cursor) * kExportAudioChannels,
        interleaved.data() + (cursor - start_sample) * kExportAudioChannels);
    cursor = last;
  }
  next_read_ = end_sample;
  return true;
}

}  // namespace lynxtron
