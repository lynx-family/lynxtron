// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_manager.h"

#include <cmath>
#include <limits>
#include <string>
#include <utility>

#include "base/base64.h"
#include "base/check.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/task/bind_post_task.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "shell/api/lynx_view/export/export_media_writer.h"
#include "shell/api/lynx_view/export/export_module.h"
#include "shell/api/lynx_view/export/export_resource_fetcher.h"
#include "shell/api/lynx_view/export/export_video_view.h"
#include "shell/api/lynx_view/lynx_view.h"
#include "shell/common/gin_helper/dictionary.h"
#include "shell/common/gin_helper/error_thrower.h"
#include "shell/common/global_thread.h"
#include "ui/gfx/geometry/size.h"

namespace lynxtron {
namespace {

constexpr std::string_view kCanvasPictureChannel = "pictureExport";

std::string WriteCanvasPicture(const base::FilePath& output_path,
                               std::string data_url) {
  constexpr std::string_view kPrefix = "data:image/png;base64,";
  std::string png;
  if (!std::string_view(data_url).starts_with(kPrefix) ||
      !base::Base64Decode(std::string_view(data_url).substr(kPrefix.size()),
                          &png)) {
    return "Invalid Canvas PNG data URL";
  }

  constexpr std::string_view kPngHeader("\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16);
  constexpr std::string_view kPngEnd("\0\0\0\0IEND\xae\x42\x60\x82", 12);
  if (png.size() < 45 || !std::string_view(png).starts_with(kPngHeader) ||
      !std::string_view(png).ends_with(kPngEnd)) {
    return "Invalid Canvas PNG";
  }

  if (!base::ImportantFileWriter::WriteFileAtomically(output_path, png)) {
    return "Could not write Canvas PNG";
  }
  return {};
}

}  // namespace

std::unique_ptr<WindowlessManager> CreateExportWindowlessManager() {
  return ExportManager::Create();
}

std::unique_ptr<ExportManager> ExportManager::Create() {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  auto renderer = ExportWindowlessRenderer::Create();
  if (!renderer) {
    return nullptr;
  }
  return std::unique_ptr<ExportManager>(new ExportManager(std::move(renderer)));
}

ExportManager::ExportManager(std::shared_ptr<ExportWindowlessRenderer> renderer)
    : renderer_(std::move(renderer)),
      resource_fetcher_(std::make_shared<ExportResourceFetcher>()),
      vsync_monitor_(std::make_shared<ExportVSyncMonitor>()),
      view_exporter_handlers_(std::make_shared<ViewExporterHandlers>()) {
  SetViewExporterHandlers({});
  auto notify =
      base::BindPostTask(GetUIThreadTaskRunner(),
                         base::BindRepeating(&ExportManager::OnTickComplete,
                                             weak_factory_.GetWeakPtr()));
  vsync_monitor_->SetFrameTickCompleteCallback(
      [notify = std::move(notify)](uint64_t, int64_t frame_start_ns) {
        notify.Run(frame_start_ns);
      });
}

ExportManager::~ExportManager() {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
}

void ExportManager::OnDestroy() {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  lynx_view_ = nullptr;
  renderer_->StopPreparingFrames();
  export_startup_timer_.Stop();
  if (pipeline_) {
    pipeline_->Cancel();
  }
  export_options_.reset();
  weak_factory_.InvalidateWeakPtrs();
  view_exporter_handlers_.reset();
}

void ExportManager::Export(ExportPipeline::Options options,
                           ExportPipeline::CompletionCallback on_complete) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  CHECK(on_complete);
  if (!lynx_view_ || !first_screen_ready_ || pipeline_) {
    GetUIThreadTaskRunner()->PostTask(
        FROM_HERE, base::BindOnce(std::move(on_complete),
                                  ExportPipeline::Result::kRejected));
    return;
  }

  pipeline_ = std::make_unique<ExportPipeline>(
      lynx_view_.get(), renderer_, vsync_monitor_, std::move(options),
      next_video_tick_ns_,
      base::BindRepeating(&ExportVideoFrameFence::PrepareFrame,
                          video_frame_fence_.GetWeakPtr()),
      base::BindOnce(&ExportManager::OnExportComplete,
                     weak_factory_.GetWeakPtr(), std::move(on_complete)));
  pipeline_->Start();
}

void ExportManager::OnExportComplete(
    ExportPipeline::CompletionCallback on_complete,
    ExportPipeline::Result result) {
  next_video_tick_ns_ = pipeline_->next_video_tick_ns();
  video_frame_fence_.Cancel();
  pipeline_.reset();
  export_options_.reset();
  GetUIThreadTaskRunner()->PostTask(
      FROM_HERE, base::BindOnce(std::move(on_complete), result));
}

void ExportManager::RegisterNativeModules(lynx_view_builder_t* builder) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  auto* module = new ExportModule(view_exporter_handlers_);
  lynx_view_builder_register_extension_module(
      builder, "ViewExporter", &ExportModule::Create, false, module);
  const auto create_video = [](void* opaque) -> lynx_native_view_t* {
    auto* manager = static_cast<ExportManager*>(opaque);
    if (!manager->lynx_view_) {
      return nullptr;
    }
    auto* video = new ExportVideoView(manager->video_frame_fence_.GetWeakPtr(),
                                      manager->resource_fetcher_);
    return video->native_view();
  };
  lynx_view_builder_register_native_view(builder, "video", create_video, this);
  lynx_view_builder_register_native_view(builder, "x-alpha-video", create_video,
                                         this);
}

void ExportManager::SetViewExporterHandlers(ViewExporterHandlers handlers) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  handlers.ack = base::BindRepeating(
      [](base::WeakPtr<ExportManager> manager,
         const decltype(ViewExporterHandlers::ack)& ack, std::string seq,
         std::string video_times_json) {
        if (manager && manager->pipeline_) {
          manager->pipeline_->OnFrameAcknowledged(seq);
        }
        if (ack) {
          ack.Run(std::move(seq), std::move(video_times_json));
        }
      },
      weak_factory_.GetWeakPtr(), std::move(handlers.ack));
  handlers.report = base::BindRepeating(
      [](base::WeakPtr<ExportManager> manager,
         const decltype(ViewExporterHandlers::report)& report,
         std::string channel, std::string json) {
        if (manager && !manager->canvas_capture_id_.empty() &&
            channel == kCanvasPictureChannel) {
          manager->OnCanvasPictureReport(json);
        } else if (report) {
          report.Run(std::move(channel), std::move(json));
        }
      },
      weak_factory_.GetWeakPtr(), std::move(handlers.report));
  *view_exporter_handlers_ = std::move(handlers);
}

void ExportManager::OnLynxViewCreated(LynxView* view) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  DCHECK(view);
  DCHECK(!lynx_view_);
  lynx_view_ = view;
}

void ExportManager::OnFirstScreen() {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  if (!lynx_view_ || !canvas_capture_id_.empty() || first_screen_ready_ ||
      initial_draw_pending_) {
    return;
  }
  initial_draw_pending_ = true;
  renderer_->DrawInitialFrame(base::BindOnce(
      &ExportManager::OnInitialDrawComplete, weak_factory_.GetWeakPtr()));
}

bool ExportManager::OnTemplateLoad(const gin_helper::Dictionary& options,
                                   const gfx::Size& pixel_size,
                                   std::string& global_props) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  if (export_options_) {
    LOG(ERROR) << "Cannot load another template during an explicit export";
    return false;
  }

  if (options.IsEmpty()) {
    resource_fetcher_->Configure({}, {});
    template_load_started_ = true;
    return true;
  }
  // First-screen callbacks do not identify which load they belong to.
  if (template_load_started_) {
    LOG(ERROR) << "An explicit export requires the view's first load";
    return false;
  }

  gin_helper::ErrorThrower thrower(options.isolate());
  std::string mode;
  std::string output_path;
  if (!options.Get("export_mode", &mode) ||
      (mode != "picture" && mode != "video")) {
    thrower.ThrowTypeError("Export export_mode must be 'picture' or 'video'");
    return false;
  }
  if (mode == "video" && !ExportMediaWriter::IsSupported()) {
    thrower.ThrowError("MP4 export is not available in this build");
    return false;
  }
  if (!options.Get("output_path", &output_path) || output_path.empty()) {
    thrower.ThrowTypeError("Export output_path must be a non-empty string");
    return false;
  }
  ExportPipeline::Options request;
  request.output_path = base::FilePath::FromUTF8Unsafe(output_path);
  std::string picture_mode = "canvas";
  if (options.Has("picture_mode")) {
    if (mode != "picture" || !options.Get("picture_mode", &picture_mode) ||
        (picture_mode != "canvas" && picture_mode != "ui")) {
      thrower.ThrowTypeError(
          "Export picture_mode must be 'canvas' or 'ui' and requires "
          "export_mode 'picture'");
      return false;
    }
  }
  if (mode == "video") {
    request.mode = ExportPipeline::Mode::kVideo;
    double duration;
    if (!options.Get("fps", &request.fps) || request.fps <= 0 ||
        !options.Get("duration", &duration) || !std::isfinite(duration) ||
        duration <= 0) {
      thrower.ThrowTypeError(
          "Export video export requires a positive integer fps and "
          "a finite positive duration in seconds");
      return false;
    }
    if (options.Has("start") &&
        (!options.Get("start", &request.start_seconds) ||
         !std::isfinite(request.start_seconds) || request.start_seconds < 0)) {
      thrower.ThrowTypeError(
          "Export start must be a finite non-negative number");
      return false;
    }
    const double frame_count = std::ceil(duration * request.fps);
    if (frame_count > std::numeric_limits<int>::max()) {
      thrower.ThrowTypeError("Export requests too many frames");
      return false;
    }
    request.frame_count = static_cast<int>(frame_count);
  }

  if (options.Has("with_audio")) {
    v8::Local<v8::Value> with_audio;
    if (!options.Get("with_audio", &with_audio) || !with_audio->IsBoolean()) {
      thrower.ThrowTypeError("Export with_audio must be a boolean");
      return false;
    }
    request.with_audio = with_audio->IsTrue();
  }

  std::string media;
  if (options.Has("media") && (!options.Get("media", &media) || media.empty() ||
                               media.find('\0') != std::string::npos)) {
    thrower.ThrowTypeError("Export media must be a directory path");
    return false;
  }
  std::string resource_mapping;
  if (options.Has("resource_mapping") &&
      (!options.Get("resource_mapping", &resource_mapping) ||
       resource_mapping.empty() ||
       resource_mapping.find('\0') != std::string::npos)) {
    thrower.ThrowTypeError("Export resource_mapping must be a JSON file path");
    return false;
  }
  const std::string resource_error = resource_fetcher_->Configure(
      base::FilePath::FromUTF8Unsafe(media),
      base::FilePath::FromUTF8Unsafe(resource_mapping));
  if (!resource_error.empty()) {
    if (resource_mapping.empty()) {
      LOG(ERROR) << resource_error;
    } else {
      thrower.ThrowError(resource_error);
    }
    return false;
  }
  if (mode == "picture" && picture_mode == "canvas") {
    if (pixel_size.IsEmpty()) {
      thrower.ThrowTypeError("Canvas export requires a positive picture size");
      return false;
    }
    auto props = base::JSONReader::ReadDict(
        global_props.empty() ? std::string_view("{}")
                             : std::string_view(global_props),
        base::JSON_PARSE_RFC);
    if (!props) {
      thrower.ThrowTypeError("Canvas export globalProps must be a JSON object");
      return false;
    }
    auto id = base::Uuid::GenerateRandomV4().AsLowercaseString();
    base::Value::Dict capture;
    capture.Set("id", id);
    capture.Set("width", pixel_size.width());
    capture.Set("height", pixel_size.height());
    props->Set("canvasCapture", std::move(capture));
    auto json = base::WriteJson(*props);
    if (!json) {
      thrower.ThrowError("Cannot serialize Canvas export globalProps");
      return false;
    }
    global_props = std::move(*json);
    canvas_capture_id_ = std::move(id);
  }
  template_load_started_ = true;
  export_options_ = std::move(request);
  export_startup_timer_.Start(
      FROM_HERE, base::Seconds(5),
      base::BindOnce(
          &ExportManager::FailExportStartup, weak_factory_.GetWeakPtr(),
          canvas_capture_id_.empty()
              ? std::string_view("Timed out waiting for the initial composite")
              : std::string_view("Timed out waiting for a Canvas snapshot")));
  return true;
}

void ExportManager::OnCanvasPictureReport(const std::string& json) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  if (!export_options_ || canvas_write_pending_) {
    return;
  }
  auto report = base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  const auto* id = report ? report->FindString("id") : nullptr;
  if (!id || *id != canvas_capture_id_) {
    return;
  }
  if (const auto* error = report->FindString("error");
      error && !error->empty()) {
    FinishCanvasPicture(*error);
    return;
  }
  auto* data_url = report->FindString("dataUrl");
  if (!data_url) {
    FinishCanvasPicture("Canvas snapshot did not include PNG data");
    return;
  }

  export_startup_timer_.Stop();
  canvas_write_pending_ = true;
  if (!base::ThreadPool::PostTaskAndReplyWithResult(
          FROM_HERE, {base::MayBlock()},
          base::BindOnce(&WriteCanvasPicture, export_options_->output_path,
                         std::move(*data_url)),
          base::BindOnce(&ExportManager::FinishCanvasPicture,
                         weak_factory_.GetWeakPtr()))) {
    FinishCanvasPicture("Could not schedule Canvas PNG write");
  }
}

void ExportManager::FinishCanvasPicture(const std::string& error) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  export_startup_timer_.Stop();
  canvas_write_pending_ = false;
  const auto output_path = export_options_->output_path.AsUTF8Unsafe();
  export_options_.reset();
  if (error.empty()) {
    LOG(INFO) << "Export wrote " << output_path;
  } else {
    LOG(ERROR) << error << ": " << output_path;
  }
  NotifyExportComplete(output_path, error);
}

std::shared_ptr<lynx::pub::LynxGenericResourceFetcher>
ExportManager::resource_fetcher() const {
  return resource_fetcher_;
}

void ExportManager::OnReceivedError(int error_code, std::string_view message) {
  // The public view callback carries the main bundle parse error as a number.
  constexpr int kAppBundleLoadParseFailed = 10204;
  if (error_code == kAppBundleLoadParseFailed ||
      message.starts_with("Failed to load template ") ||
      message.starts_with("Failed to verify template ")) {
    FailExportStartup(message);
  }
}

void ExportManager::FailExportStartup(std::string_view reason) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  if (!export_options_ || pipeline_ || canvas_write_pending_) {
    return;
  }
  export_startup_timer_.Stop();
  const std::string output_path = export_options_->output_path.AsUTF8Unsafe();
  export_options_.reset();
  export_startup_failed_ = true;
  LOG(ERROR) << "Export could not start: " << reason;
  GetUIThreadTaskRunner()->PostTask(
      FROM_HERE, base::BindOnce(&ExportManager::NotifyExportComplete,
                                weak_factory_.GetWeakPtr(), output_path,
                                std::string(reason)));
}

void ExportManager::OnInitialDrawComplete(
    lynx_windowless_draw_result_e result) {
  DCHECK_CURRENTLY_ON(GlobalThread::UI);
  export_startup_timer_.Stop();
  initial_draw_pending_ = false;
  first_screen_ready_ = result == kLynxWindowlessDrawSubmitted;
  if (!first_screen_ready_) {
    LOG(ERROR) << "Export initial draw did not complete successfully: "
               << result;
    FailExportStartup("Export initial draw did not complete successfully");
    return;
  }
  if (export_startup_failed_) {
    return;
  }

  ExportPipeline::Options options;
  const bool explicit_export = export_options_.has_value();
  if (explicit_export) {
    options = std::move(*export_options_);
  } else {
    base::FilePath temp_dir;
    if (!base::GetTempDir(&temp_dir)) {
      LOG(ERROR) << "Could not find a temporary directory for export";
      return;
    }
    options.output_path = temp_dir.AppendASCII(
        "lynxtron-export-" +
        base::Uuid::GenerateRandomV4().AsLowercaseString() + ".png");
  }
  auto on_complete = base::BindOnce(&ExportManager::ReportExportResult,
                                    weak_factory_.GetWeakPtr(),
                                    options.output_path, explicit_export);
  Export(std::move(options), std::move(on_complete));
}

void ExportManager::ReportExportResult(const base::FilePath& path,
                                       bool explicit_export,
                                       ExportPipeline::Result result) {
  const std::string output_path = path.AsUTF8Unsafe();
  std::string error;
  switch (result) {
    case ExportPipeline::Result::kSuccess:
      LOG(INFO) << "Export wrote " << output_path;
      break;
    case ExportPipeline::Result::kRejected:
      error = "Export was rejected";
      break;
    case ExportPipeline::Result::kFailed:
      error = "Export failed";
      break;
    case ExportPipeline::Result::kCancelled:
      error = "Export was cancelled";
      break;
  }
  if (!error.empty() && result != ExportPipeline::Result::kCancelled) {
    LOG(ERROR) << error << ": " << output_path;
  }
  if (explicit_export) {
    NotifyExportComplete(output_path, error);
  }
}

void ExportManager::NotifyExportComplete(const std::string& output_path,
                                         const std::string& error) {
  // A JS listener may close the window and destroy the manager synchronously.
  auto callback = export_completion_callback_;
  if (callback) {
    callback.Run(output_path, error);
  }
}

void ExportManager::OnTickComplete(int64_t frame_start_ns) {
  if (pipeline_) {
    pipeline_->OnTickComplete(frame_start_ns);
  }
}

}  // namespace lynxtron
