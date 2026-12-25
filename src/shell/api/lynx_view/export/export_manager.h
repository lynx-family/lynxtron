// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_MANAGER_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_MANAGER_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "shell/api/lynx_view/export/export_pipeline.h"
#include "shell/api/lynx_view/export/export_video_frame_fence.h"
#include "shell/api/lynx_view/export/export_vsync_monitor.h"
#include "shell/api/lynx_view/export/export_windowless_renderer.h"
#include "shell/api/lynx_view/windowless_manager.h"

namespace lynxtron {

class ExportResourceFetcher;
struct ViewExporterHandlers;

// Owns export components for one view. Use and destroy on the UI thread.
class ExportManager final : public WindowlessManager {
 public:
  static std::unique_ptr<ExportManager> Create();
  ~ExportManager() override;

  std::shared_ptr<lynx::pub::LynxWindowlessRenderer> renderer() const override {
    return renderer_;
  }
  std::shared_ptr<lynx::pub::LynxVSyncMonitor> vsync_monitor() const override {
    return vsync_monitor_;
  }

  void RegisterNativeModules(lynx_view_builder_t* builder) override;
  void SetViewExporterHandlers(ViewExporterHandlers handlers);
  void OnLynxViewCreated(LynxView* view) override;
  void OnFirstScreen() override;
  bool OnTemplateLoad(const gin_helper::Dictionary& options,
                      const gfx::Size& pixel_size,
                      std::string& global_props) override;
  void OnReceivedError(int error_code, std::string_view message) override;
  std::shared_ptr<lynx::pub::LynxGenericResourceFetcher> resource_fetcher()
      const override;
  void OnDestroy() override;

 private:
  explicit ExportManager(std::shared_ptr<ExportWindowlessRenderer> renderer);
  void OnTickComplete(int64_t frame_start_ns);
  void OnInitialDrawComplete(lynx_windowless_draw_result_e result);
  void Export(ExportPipeline::Options options,
              ExportPipeline::CompletionCallback on_complete);
  void OnExportComplete(ExportPipeline::CompletionCallback on_complete,
                        ExportPipeline::Result result);
  void FailExportStartup(std::string_view reason);
  void OnCanvasPictureReport(const std::string& json);
  void FinishCanvasPicture(const std::string& error);
  void ReportExportResult(const base::FilePath& output_path,
                          bool explicit_export,
                          ExportPipeline::Result result);
  void NotifyExportComplete(const std::string& output_path,
                            const std::string& error);

  std::shared_ptr<ExportWindowlessRenderer> renderer_;
  const std::shared_ptr<ExportResourceFetcher> resource_fetcher_;
  raw_ptr<LynxView> lynx_view_ = nullptr;
  bool first_screen_ready_ = false;
  bool initial_draw_pending_ = false;
  bool template_load_started_ = false;
  bool export_startup_failed_ = false;
  std::optional<ExportPipeline::Options> export_options_;
  std::string canvas_capture_id_;
  bool canvas_write_pending_ = false;
  base::OneShotTimer export_startup_timer_;
  std::shared_ptr<ExportVSyncMonitor> vsync_monitor_;
  std::shared_ptr<ViewExporterHandlers> view_exporter_handlers_;
  ExportVideoFrameFence video_frame_fence_;
  std::unique_ptr<ExportPipeline> pipeline_;
  int64_t next_video_tick_ns_ = 0;
  base::WeakPtrFactory<ExportManager> weak_factory_{this};
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_MANAGER_H_
