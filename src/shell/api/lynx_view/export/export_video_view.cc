// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_video_view.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <string_view>
#include <utility>
#include <vector>

#include "base/files/scoped_temp_dir.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/logging.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "shell/api/lynx_view/export/export_resource_fetcher.h"
#include "shell/api/lynx_view/export/export_video_frame_fence.h"
#include "shell/common/file_url_util.h"
#include "shell/ui/gfx/geometry/rect.h"
#include "third_party/zlib/google/zip_reader.h"
#include "url/url_util.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/mathematics.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

namespace lynxtron {
namespace {

bool IsAlphaArchive(std::string_view source) {
  return source.substr(0, source.find_first_of("?#")).ends_with(".zip");
}

struct AlphaVideo {
  std::shared_ptr<const base::ScopedTempDir> directory;
  base::FilePath video;
  gfx::Size content_size;
  gfx::Size packed_size;
  gfx::Rect rgb;
  gfx::Rect mask;
};

bool ReadAlphaRect(const base::Value::Dict& config,
                   std::string_view name,
                   const gfx::Size& bounds,
                   gfx::Rect& rect) {
  const auto* values = config.FindList(name);
  if (!values || values->size() != 4) {
    return false;
  }
  const int x = (*values)[0].GetIfInt().value_or(-1);
  const int y = (*values)[1].GetIfInt().value_or(-1);
  const int w = (*values)[2].GetIfInt().value_or(0);
  const int h = (*values)[3].GetIfInt().value_or(0);
  if (x < 0 || y < 0 || w <= 0 || h <= 0 || x > bounds.width() - w ||
      y > bounds.height() - h) {
    return false;
  }
  rect = gfx::Rect(x, y, w, h);
  return true;
}

std::optional<AlphaVideo> OpenAlphaArchive(const std::string& source) {
  auto path = base::FilePath::FromUTF8Unsafe(source);
  if (url::FindAndCompareScheme(source, "file", nullptr) &&
      !FileURLToFilePath(GURL(source), &path)) {
    return std::nullopt;
  }
  zip::ZipReader reader;
  if (!reader.Open(path)) {
    return std::nullopt;
  }
  std::string json;
  while (const auto* entry = reader.Next()) {
    if (!entry->is_directory && !entry->is_unsafe &&
        entry->path_in_original_encoding == "config.json") {
      if (!reader.ExtractCurrentEntryToString(1024 * 1024, &json)) {
        return std::nullopt;
      }
      break;
    }
  }
  const auto root = base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!root) {
    return std::nullopt;
  }
  const auto* config = root->FindDict("portrait");
  if (!config) {
    config = root->FindDict("info");
  }
  if (!config) {
    config = &*root;
  }
  const auto* video = config->FindString("path");
  if (!video || video->empty() || video->front() == '/' ||
      video->find('\\') != std::string::npos ||
      video->find("..") != std::string::npos ||
      video->find('\0') != std::string::npos) {
    return std::nullopt;
  }
  AlphaVideo alpha;
  alpha.content_size = gfx::Size(config->FindInt("w").value_or(0),
                                 config->FindInt("h").value_or(0));
  alpha.packed_size = gfx::Size(config->FindInt("videoW").value_or(0),
                                config->FindInt("videoH").value_or(0));
  if (alpha.content_size.IsEmpty() || alpha.packed_size.IsEmpty() ||
      !ReadAlphaRect(*config, "rgbFrame", alpha.packed_size, alpha.rgb) ||
      !ReadAlphaRect(*config, "aFrame", alpha.packed_size, alpha.mask)) {
    return std::nullopt;
  }
  reader.Close();
  if (!reader.Open(path)) {
    return std::nullopt;
  }
  while (const auto* entry = reader.Next()) {
    if (entry->is_directory || entry->is_unsafe ||
        entry->path_in_original_encoding != *video) {
      continue;
    }
    auto directory = std::make_unique<base::ScopedTempDir>();
    if (!directory->CreateUniqueTempDir()) {
      return std::nullopt;
    }
    // Never use the entry name as a destination on disk.
    alpha.video = directory->GetPath().AppendASCII("packed.mp4");
    zip::FilePathWriterDelegate writer(alpha.video);
    constexpr uint64_t kMaxPayloadBytes = uint64_t{4} * 1024 * 1024 * 1024;
    if (!reader.ExtractCurrentEntry(&writer, kMaxPayloadBytes)) {
      return std::nullopt;
    }
    alpha.directory = std::shared_ptr<const base::ScopedTempDir>(
        directory.release(),
        base::OnTaskRunnerDeleter(
            base::SequencedTaskRunner::GetCurrentDefault()));
    return alpha;
  }
  return std::nullopt;
}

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
  std::string audio_source;
  std::shared_ptr<const base::ScopedTempDir> source_directory;
};

class ExportVideoView::Decoder {
 public:
  ~Decoder() { Close(); }

  DecodedFrame Decode(std::string source,
                      bool alpha_archive,
                      double seconds,
                      int width,
                      int height,
                      AlphaFit alpha_fit,
                      std::optional<uint64_t> presented_frame,
                      bool collect_audio) {
    if (source != source_ || alpha_archive != alpha_.has_value()) {
      Close();
      if (alpha_archive) {
        alpha_ = OpenAlphaArchive(source);
        if (!alpha_) {
          LOG(ERROR) << "Could not open export alpha video archive: " << source;
          return {};
        }
      }
      if (!Open(alpha_ ? alpha_->video.AsUTF8Unsafe() : source) ||
          (alpha_ && !codec_)) {
        Close();
        return {};
      }
      source_ = source;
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
        auto alpha = std::move(alpha_);
        Close();
        alpha_ = std::move(alpha);
        if (!Open(alpha_ ? alpha_->video.AsUTF8Unsafe() : source) ||
            (alpha_ && !codec_)) {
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
    if (alpha_) {
      if (!RenderAlpha(width, height, alpha_fit, frame)) {
        return {};
      }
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
  bool RenderAlpha(int width, int height, AlphaFit fit, DecodedFrame& frame) {
    constexpr int kAlignment = 32;
    const int packed_width = current_->width;
    const int packed_height = current_->height;
    const int packed_size = av_image_get_buffer_size(
        AV_PIX_FMT_RGBA, packed_width, packed_height, kAlignment);
    const int size =
        av_image_get_buffer_size(AV_PIX_FMT_RGBA, width, height, kAlignment);
    if (packed_size <= 0 || size <= 0) {
      return false;
    }
    scaler_ = sws_getCachedContext(scaler_, packed_width, packed_height,
                                   static_cast<AVPixelFormat>(current_->format),
                                   packed_width, packed_height, AV_PIX_FMT_RGBA,
                                   SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!scaler_) {
      return false;
    }
    const auto* params = stream_->codecpar;
    const auto color_space = current_->colorspace == AVCOL_SPC_UNSPECIFIED
                                 ? params->color_space
                                 : current_->colorspace;
    const auto color_range = current_->color_range == AVCOL_RANGE_UNSPECIFIED
                                 ? params->color_range
                                 : current_->color_range;
    int colorspace = SWS_CS_ITU601;
    switch (color_space) {
      case AVCOL_SPC_BT709:
        colorspace = SWS_CS_ITU709;
        break;
      case AVCOL_SPC_BT2020_NCL:
      case AVCOL_SPC_BT2020_CL:
        colorspace = SWS_CS_BT2020;
        break;
      case AVCOL_SPC_SMPTE240M:
        colorspace = SWS_CS_SMPTE240M;
        break;
      case AVCOL_SPC_FCC:
        colorspace = SWS_CS_FCC;
        break;
      default:
        break;
    }
    const auto* pixel_format =
        av_pix_fmt_desc_get(static_cast<AVPixelFormat>(current_->format));
    const bool full_range =
        color_range == AVCOL_RANGE_JPEG ||
        (pixel_format &&
         std::string_view(pixel_format->name).starts_with("yuvj"));
    const int* coefficients = sws_getCoefficients(colorspace);
    sws_setColorspaceDetails(scaler_, coefficients, full_range, coefficients, 1,
                             0, 1 << 16, 1 << 16);
    packed_rgba_.resize(static_cast<size_t>(packed_size) +
                        AV_INPUT_BUFFER_PADDING_SIZE);
    uint8_t* output[] = {packed_rgba_.data(), nullptr, nullptr, nullptr};
    const int strides[] = {packed_size / packed_height, 0, 0, 0};
    if (sws_scale(scaler_, current_->data, current_->linesize, 0, packed_height,
                  output, strides) != packed_height) {
      return false;
    }

    int left = 0;
    int top = 0;
    int draw_width = width;
    int draw_height = height;
    double u_span = 1;
    double v_span = 1;
    const double aspect = static_cast<double>(alpha_->content_size.width()) /
                          alpha_->content_size.height();
    const double target_aspect = static_cast<double>(width) / height;
    if (fit == AlphaFit::kCover) {
      u_span = std::min(1.0, target_aspect / aspect);
      v_span = std::min(1.0, aspect / target_aspect);
    } else if (fit == AlphaFit::kContain) {
      const double fitted_width = std::min<double>(width, height * aspect);
      const double fitted_height = std::min<double>(height, width / aspect);
      draw_width = std::max(1, static_cast<int>(std::round(fitted_width)));
      draw_height = std::max(1, static_cast<int>(std::round(fitted_height)));
      left = std::min(width - draw_width,
                      static_cast<int>(std::round((width - fitted_width) / 2)));
      top =
          std::min(height - draw_height,
                   static_cast<int>(std::round((height - fitted_height) / 2)));
    }

    struct SampleAxis {
      int first;
      int second;
      double weight;
    };
    // Match linear texture sampling: the two regions share logical UVs.
    auto axis = [](int index, int count, double span, int origin, int length,
                   int encoded_size, int decoded_size) {
      const double t = (1 - span) / 2 + span * (index + 0.5) / count;
      const double position =
          std::clamp((origin + t * length) * decoded_size / encoded_size - 0.5,
                     0.0, static_cast<double>(decoded_size - 1));
      const int first = static_cast<int>(position);
      return SampleAxis{first, std::min(first + 1, decoded_size - 1),
                        position - first};
    };
    auto sample = [&](SampleAxis x, SampleAxis y, int channel) {
      const auto* row0 =
          packed_rgba_.data() + static_cast<size_t>(y.first) * strides[0];
      const auto* row1 =
          packed_rgba_.data() + static_cast<size_t>(y.second) * strides[0];
      const size_t a = static_cast<size_t>(x.first) * 4 + channel;
      const size_t b = static_cast<size_t>(x.second) * 4 + channel;
      return std::lerp(std::lerp(row0[a], row0[b], x.weight),
                       std::lerp(row1[a], row1[b], x.weight), y.weight);
    };
    std::vector<SampleAxis> rgb_x;
    std::vector<SampleAxis> mask_x;
    rgb_x.reserve(draw_width);
    mask_x.reserve(draw_width);
    for (int x = 0; x < draw_width; ++x) {
      rgb_x.push_back(axis(x, draw_width, u_span, alpha_->rgb.x(),
                           alpha_->rgb.width(), alpha_->packed_size.width(),
                           packed_width));
      mask_x.push_back(axis(x, draw_width, u_span, alpha_->mask.x(),
                            alpha_->mask.width(), alpha_->packed_size.width(),
                            packed_width));
    }
    frame.stride = size / height;
    frame.rgba.resize(size);
    for (int y = 0; y < draw_height; ++y) {
      const auto rgb_y =
          axis(y, draw_height, v_span, alpha_->rgb.y(), alpha_->rgb.height(),
               alpha_->packed_size.height(), packed_height);
      const auto mask_y =
          axis(y, draw_height, v_span, alpha_->mask.y(), alpha_->mask.height(),
               alpha_->packed_size.height(), packed_height);
      auto* pixel = frame.rgba.data() +
                    static_cast<size_t>(top + y) * frame.stride + left * 4;
      for (int x = 0; x < draw_width; ++x, pixel += 4) {
        const double opacity = sample(mask_x[x], mask_y, 0);
        // Clay expects premultiplied RGBA.
        for (int channel = 0; channel < 3; ++channel) {
          pixel[channel] = static_cast<uint8_t>(
              std::lround(sample(rgb_x[x], rgb_y, channel) * opacity / 255.0));
        }
        pixel[3] = static_cast<uint8_t>(std::lround(opacity));
      }
    }
    return true;
  }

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
      if (alpha_) {
        frame.audio_source = alpha_->video.AsUTF8Unsafe();
        frame.source_directory = alpha_->directory;
      }
      frame.source_origin_sample =
          av_rescale_q(start_pts_, stream_->time_base,
                       AVRational{1, kExportAudioSampleRate});
    }
  }

  bool Open(const std::string& source) {
    const AVInputFormat* input_format =
        alpha_ ? av_find_input_format("mov") : nullptr;
    if (alpha_ && !input_format) {
      return false;
    }
    AVDictionary* options = nullptr;
    av_dict_set(&options, "protocol_whitelist", "file", 0);
    const int opened =
        avformat_open_input(&format_, source.c_str(), input_format, &options);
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
    alpha_.reset();
    stream_ = nullptr;
    audio_stream_index_.reset();
    start_pts_ = 0;
    draining_ = false;
    source_.clear();
  }

  std::string source_;
  std::optional<AlphaVideo> alpha_;
  std::vector<uint8_t> packed_rgba_;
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
  if (attrs.HasProperty("object-fit")) {
    const auto fit = attrs.GetProperty("object-fit").StdString();
    AlphaFit new_fit = AlphaFit::kCover;
    if (fit == "contain") {
      new_fit = AlphaFit::kContain;
    } else if (fit == "fill") {
      new_fit = AlphaFit::kFill;
    }
    if (new_fit != alpha_fit_) {
      alpha_fit_ = new_fit;
      presented_frame_.reset();
      ++revision_;
    }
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
  auto fetcher = resource_fetcher_.lock();
  const base::FilePath path =
      fetcher ? fetcher->ResolveMediaPath(source_) : base::FilePath();
  if (!path.empty()) {
    source = path.AsUTF8Unsafe();
  } else if (url::FindAndCompareScheme(source_, "media", nullptr)) {
    LOG(ERROR) << "Cannot resolve export video URL: " << source_;
    std::move(done).Run(false, std::nullopt);
    return;
  }
  std::optional<ExportAudioInput> audio_input;
  if (collect_audio) {
    audio_input = ExportAudioInput{.node_id = node_id_,
                                   .source_generation = source_generation_,
                                   .resolved_source = source,
                                   .source_directory = {},
                                   .source_time_seconds = *target_seconds_,
                                   .volume = volume_,
                                   .muted = muted_};
  }
  if (decoder_.is_null()) {
    decoder_.emplace(base::ThreadPool::CreateSequencedTaskRunner(
        {base::MayBlock(), base::TaskPriority::USER_VISIBLE}));
  }
  const bool alpha_archive = IsAlphaArchive(source_) || IsAlphaArchive(source);
  decoder_.AsyncCall(&Decoder::Decode)
      .WithArgs(std::move(source), alpha_archive, *target_seconds_, width_,
                height_, alpha_fit_, presented_frame_, collect_audio)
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
    if (frame.source_directory) {
      audio_input->resolved_source = std::move(frame.audio_source);
      audio_input->source_directory = std::move(frame.source_directory);
    }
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
