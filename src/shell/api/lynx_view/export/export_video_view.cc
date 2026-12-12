// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_video_view.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/task/thread_pool.h"
#include "shell/api/lynx_view/export/export_resource_fetcher.h"
#include "shell/api/lynx_view/export/export_video_frame_fence.h"
#include "url/url_util.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/mathematics.h>
#include <libswscale/swscale.h>
}

namespace lynxtron {
namespace {

float ReadVolume(const lynx::pub::LynxValue& value) {
  switch (value.Type()) {
    case lynx_value_double:
    case lynx_value_int32:
    case lynx_value_uint32:
    case lynx_value_int64:
    case lynx_value_uint64: {
      const double volume = value.Number();
      return std::isfinite(volume)
                 ? static_cast<float>(std::clamp(volume, 0.0, 1.0))
                 : 1.0f;
    }
    default:
      return 1.0f;
  }
}

}  // namespace

struct ExportVideoView::DecodedFrame {
  std::optional<uint64_t> id;
  int stride = 0;
  std::vector<uint8_t> rgba;
  bool audio_only = false;
  int audio_stream_index = -1;
  int64_t source_origin_sample = 0;
};

class ExportVideoView::Decoder {
 public:
  ~Decoder() { Close(); }

  DecodedFrame Decode(std::string source,
                      double seconds,
                      int width,
                      int height,
                      std::optional<uint64_t> presented_frame,
                      bool collect_audio) {
    if (source != source_) {
      Close();
      if (!Open(source)) {
        Close();
        return {};
      }
      source_ = std::move(source);
    }
    // For audio-only sources Open() sets the timing stream but no video codec.
    if (!codec_) {
      DecodedFrame frame;
      frame.audio_only = true;
      if (collect_audio) {
        SetAudioMetadata(frame);
      }
      return frame;
    }
    // Do not lose an exact frame boundary to rounding in the JS time value.
    const long double ticks =
        static_cast<long double>(
            std::nextafter(seconds, std::numeric_limits<double>::infinity())) *
            stream_->time_base.den / stream_->time_base.num +
        start_pts_;
    if (ticks >= std::numeric_limits<int64_t>::max()) {
      return {};
    }
    const int64_t target = static_cast<int64_t>(std::floor(ticks));
    const int64_t current_pts =
        current_->data[0] ? current_->best_effort_timestamp : start_pts_;
    const bool seek_backward =
        current_->data[0] && target < current_pts && target < last_target_;
    const bool seek_forward =
        !draining_ && ticks - current_pts > 2.0L * stream_->time_base.den /
                                                stream_->time_base.num;
    if (seek_backward || seek_forward) {
      if (av_seek_frame(format_, stream_->index, target, AVSEEK_FLAG_BACKWARD) <
          0) {
        // Fall back to decoding from the start on a failed seek.
        source = std::move(source_);
        Close();
        if (!Open(source)) {
          Close();
          return {};
        }
        source_ = std::move(source);
      } else {
        avcodec_flush_buffers(codec_);
        av_frame_unref(current_);
        av_frame_unref(next_);
        draining_ = false;
      }
    }
    last_target_ = target;

    // Keep one frame of lookahead so variable frame rates use presentation
    // timestamps. Clamp requests outside the clip to its first or last frame.
    for (;;) {
      if (!next_->data[0]) {
        const int result = ReadNext();
        if (result == AVERROR_EOF) {
          break;
        }
        if (result < 0) {
          Close();
          return {};
        }
      }
      if (current_->data[0] && next_->best_effort_timestamp > target) {
        break;
      }
      av_frame_unref(current_);
      std::swap(current_, next_);
      ++frame_id_;
    }
    if (!current_->data[0]) {
      return {};
    }

    DecodedFrame frame;
    frame.id = frame_id_;
    // Return audio metadata even when reusing the same pixels.
    if (collect_audio) {
      SetAudioMetadata(frame);
    }
    if (frame.id == presented_frame) {
      return frame;
    }
    constexpr int kAlignment = 32;
    const int size =
        av_image_get_buffer_size(AV_PIX_FMT_RGBA, width, height, kAlignment);
    if (size <= 0) {
      return {};
    }
    scaler_ = sws_getCachedContext(scaler_, current_->width, current_->height,
                                   static_cast<AVPixelFormat>(current_->format),
                                   width, height, AV_PIX_FMT_RGBA, SWS_BILINEAR,
                                   nullptr, nullptr, nullptr);
    if (!scaler_) {
      return {};
    }
    frame.stride = size / height;
    frame.rgba.resize(static_cast<size_t>(size) + AV_INPUT_BUFFER_PADDING_SIZE);
    uint8_t* output[] = {frame.rgba.data(), nullptr, nullptr, nullptr};
    const int strides[] = {frame.stride, 0, 0, 0};
    if (sws_scale(scaler_, current_->data, current_->linesize, 0,
                  current_->height, output, strides) != height) {
      return {};
    }
    return frame;
  }

 private:
  int AudioStreamIndex() {
    if (!audio_stream_index_) {
      audio_stream_index_ =
          av_find_best_stream(format_, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    }
    return *audio_stream_index_;
  }

  void SetAudioMetadata(DecodedFrame& frame) {
    frame.audio_stream_index = AudioStreamIndex();
    if (frame.audio_stream_index >= 0) {
      frame.source_origin_sample =
          av_rescale_q(start_pts_, stream_->time_base,
                       AVRational{1, kExportAudioSampleRate});
    }
  }

  bool Open(const std::string& source) {
    AVDictionary* options = nullptr;
    av_dict_set(&options, "protocol_whitelist", "file", 0);
    const int opened =
        avformat_open_input(&format_, source.c_str(), nullptr, &options);
    av_dict_free(&options);
    if (opened < 0 || avformat_find_stream_info(format_, nullptr) < 0) {
      return false;
    }
    int index =
        av_find_best_stream(format_, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (index >= 0 &&
        (format_->streams[index]->disposition & AV_DISPOSITION_ATTACHED_PIC)) {
      index = -1;
      for (unsigned i = 0; i < format_->nb_streams; ++i) {
        const auto* stream = format_->streams[i];
        if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO &&
            !(stream->disposition & AV_DISPOSITION_ATTACHED_PIC)) {
          index = static_cast<int>(i);
          break;
        }
      }
    }
    const bool audio_only = index < 0;
    if (audio_only) {
      index = AudioStreamIndex();
    }
    if (index < 0) {
      return false;
    }
    stream_ = format_->streams[index];
    if (stream_->time_base.num <= 0 || stream_->time_base.den <= 0) {
      return false;
    }
    if (stream_->start_time != AV_NOPTS_VALUE) {
      start_pts_ = stream_->start_time;
    } else if (format_->start_time != AV_NOPTS_VALUE) {
      start_pts_ = av_rescale_q(
          format_->start_time, AVRational{1, AV_TIME_BASE}, stream_->time_base);
    }
    if (audio_only) {
      return true;
    }
    auto* decoder = avcodec_find_decoder(stream_->codecpar->codec_id);
    if (!decoder) {
      return false;
    }
    codec_ = avcodec_alloc_context3(decoder);
    packet_ = av_packet_alloc();
    current_ = av_frame_alloc();
    next_ = av_frame_alloc();
    if (!codec_ || !packet_ || !current_ || !next_ ||
        avcodec_parameters_to_context(codec_, stream_->codecpar) < 0) {
      return false;
    }
    // Each video has its own decoder. Bound frame threading per video so
    // overlapping clips can decode concurrently.
    codec_->thread_count = 2;
    codec_->thread_type = FF_THREAD_FRAME;
    return avcodec_open2(codec_, decoder, nullptr) >= 0;
  }

  int ReadNext() {
    for (;;) {
      int result = avcodec_receive_frame(codec_, next_);
      if (result == 0) {
        return next_->best_effort_timestamp == AV_NOPTS_VALUE
                   ? AVERROR_INVALIDDATA
                   : 0;
      }
      if (result != AVERROR(EAGAIN)) {
        return result;
      }
      if (draining_) {
        return AVERROR_EOF;
      }
      do {
        av_packet_unref(packet_);
        result = av_read_frame(format_, packet_);
      } while (result >= 0 && packet_->stream_index != stream_->index);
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

  void Close() {
    sws_freeContext(scaler_);
    scaler_ = nullptr;
    av_packet_free(&packet_);
    av_frame_free(&current_);
    av_frame_free(&next_);
    avcodec_free_context(&codec_);
    avformat_close_input(&format_);
    stream_ = nullptr;
    audio_stream_index_.reset();
    start_pts_ = 0;
    draining_ = false;
    source_.clear();
  }

  std::string source_;
  AVFormatContext* format_ = nullptr;
  AVStream* stream_ = nullptr;
  AVCodecContext* codec_ = nullptr;
  AVPacket* packet_ = nullptr;
  AVFrame* current_ = nullptr;
  AVFrame* next_ = nullptr;
  SwsContext* scaler_ = nullptr;
  std::optional<int> audio_stream_index_;
  int64_t start_pts_ = 0;
  int64_t last_target_ = 0;
  uint64_t frame_id_ = 0;
  bool draining_ = false;
};

ExportVideoView::ExportVideoView(
    base::WeakPtr<ExportVideoFrameFence> frame_fence,
    std::weak_ptr<ExportResourceFetcher> resource_fetcher)
    : frame_fence_(std::move(frame_fence)),
      resource_fetcher_(std::move(resource_fetcher)) {}
ExportVideoView::~ExportVideoView() = default;

bool ExportVideoView::OnCreate() {
  if (!frame_fence_) {
    return false;
  }
  node_id_ = frame_fence_->Register(this);
  return true;
}

void ExportVideoView::OnDestroy() {
  if (frame_fence_) {
    frame_fence_->Unregister(this);
  }
  CancelFrame();
  decoder_.Reset();
}

void ExportVideoView::OnLayoutChanged(float left,
                                      float top,
                                      float width,
                                      float height,
                                      float pixel_ratio) {
  const double w = std::round(static_cast<double>(width) * pixel_ratio);
  const double h = std::round(static_cast<double>(height) * pixel_ratio);
  const bool valid =
      w > 0 && h > 0 && w <= std::numeric_limits<int>::max() &&
      h <= std::numeric_limits<int>::max() &&
      av_image_check_size(static_cast<unsigned>(w), static_cast<unsigned>(h), 0,
                          nullptr) >= 0;
  const int new_width = valid ? static_cast<int>(w) : 0;
  const int new_height = valid ? static_cast<int>(h) : 0;
  if (width_ != new_width || height_ != new_height) {
    width_ = new_width;
    height_ = new_height;
    presented_frame_.reset();
    ++revision_;
  }
}

void ExportVideoView::OnPropertiesChanged(const lynx::pub::LynxValue& attrs,
                                          const lynx::pub::LynxValue& events) {
  if (attrs.HasProperty("src")) {
    auto source = attrs.GetProperty("src").StdString();
    if (source != source_) {
      source_ = std::move(source);
      ++source_generation_;
      presented_frame_.reset();
      if (source_.empty()) {
        decoder_.Reset();
      }
      ++revision_;
    }
  }
  if (attrs.HasProperty("video-tag")) {
    auto tag = base::JSONReader::ReadDict(
        attrs.GetProperty("video-tag").StdString(), base::JSON_PARSE_RFC);
    std::optional<double> target = 0.0;
    if (tag && tag->contains("timeSeconds")) {
      target = tag->FindDouble("timeSeconds");
      if (!target || !std::isfinite(*target) || *target < 0) {
        target.reset();
      }
    }
    if (target != target_seconds_) {
      target_seconds_ = target;
      ++revision_;
    }
  }
  if (attrs.HasProperty("muted")) {
    const auto muted = attrs.GetProperty("muted");
    muted_ = muted.Type() == lynx_value_bool && muted.Bool();
  }
  if (attrs.HasProperty("volume")) {
    volume_ = ReadVolume(attrs.GetProperty("volume"));
  }
}

bool ExportVideoView::IsSurfaceEnabled() {
  return true;
}

void ExportVideoView::PrepareFrame(bool collect_audio,
                                   ExportVideoViewPrepared done) {
  if (!width_ || !height_) {
    std::move(done).Run(true, std::nullopt);
    return;
  }
  if (source_.empty()) {
    if (has_video_surface_) {
      OnFrameDecoded(revision_, std::nullopt, std::move(done), {});
    } else {
      std::move(done).Run(true, std::nullopt);
    }
    return;
  }
  if (!target_seconds_) {
    LOG(ERROR) << "Invalid export video target time";
    std::move(done).Run(false, std::nullopt);
    return;
  }
  std::string source = source_;
  if (url::FindAndCompareScheme(source_, "media", nullptr)) {
    auto fetcher = resource_fetcher_.lock();
    const base::FilePath path =
        fetcher ? fetcher->ResolveMediaPath(source_) : base::FilePath();
    if (path.empty()) {
      LOG(ERROR) << "Cannot resolve export video URL: " << source_;
      std::move(done).Run(false, std::nullopt);
      return;
    }
    source = path.AsUTF8Unsafe();
  }
  std::optional<ExportAudioInput> audio_input;
  if (collect_audio) {
    audio_input = ExportAudioInput{.node_id = node_id_,
                                   .source_generation = source_generation_,
                                   .resolved_source = source,
                                   .source_time_seconds = *target_seconds_,
                                   .volume = volume_,
                                   .muted = muted_};
  }
  if (decoder_.is_null()) {
    decoder_.emplace(base::ThreadPool::CreateSequencedTaskRunner(
        {base::MayBlock(), base::TaskPriority::USER_VISIBLE}));
  }
  decoder_.AsyncCall(&Decoder::Decode)
      .WithArgs(std::move(source), *target_seconds_, width_, height_,
                presented_frame_, collect_audio)
      .Then(base::BindOnce(&ExportVideoView::OnFrameDecoded,
                           weak_factory_.GetWeakPtr(), revision_,
                           std::move(audio_input), std::move(done)));
}

void ExportVideoView::CancelFrame() {
  weak_factory_.InvalidateWeakPtrs();
}

void ExportVideoView::OnFrameDecoded(
    uint64_t revision,
    std::optional<ExportAudioInput> audio_input,
    ExportVideoViewPrepared done,
    DecodedFrame frame) {
  if (revision != revision_ ||
      (!source_.empty() && !frame.id && !frame.audio_only)) {
    LOG(ERROR)
        << "Export video changed or could not decode the requested frame";
    std::move(done).Run(false, std::nullopt);
    return;
  }
  if (frame.audio_stream_index < 0) {
    audio_input.reset();
  } else if (audio_input) {
    audio_input->audio_stream_index = frame.audio_stream_index;
    audio_input->source_origin_sample = frame.source_origin_sample;
  }
  if ((frame.id && frame.id == presented_frame_) ||
      (frame.audio_only && !has_video_surface_)) {
    std::move(done).Run(true, std::move(audio_input));
    return;
  }
  auto* pixels =
      reinterpret_cast<uint8_t*>(AcquireSurfaceForSyncDraw(width_, height_));
  if (!pixels) {
    LOG(ERROR) << "Could not acquire the export video surface";
    std::move(done).Run(false, std::nullopt);
    return;
  }
  const size_t row_bytes = static_cast<size_t>(width_) * 4;
  if (frame.id) {
    // The compositor samples the Linux surface from the bottom left.
    for (int y = 0; y < height_; ++y) {
      std::memcpy(pixels + y * row_bytes,
                  frame.rgba.data() +
                      static_cast<size_t>(height_ - 1 - y) * frame.stride,
                  row_bytes);
    }
  } else {
    std::memset(pixels, 0, row_bytes * height_);
  }
  if (!SwapBack()) {
    LOG(ERROR) << "Could not submit the export video surface";
    std::move(done).Run(false, std::nullopt);
    return;
  }
  presented_frame_ = frame.id;
  has_video_surface_ = frame.id.has_value();
  std::move(done).Run(true, std::move(audio_input));
}

}  // namespace lynxtron
