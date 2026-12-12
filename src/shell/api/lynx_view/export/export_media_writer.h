// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_MEDIA_WRITER_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_MEDIA_WRITER_H_

#include <cstdint>
#include <memory>

#include "base/files/file_path.h"
#include "shell/api/lynx_view/export/export_audio_input.h"
#include "shell/api/lynx_view/export/export_readback_buffer_pool.h"

namespace lynxtron {

// Writes an MP4 with optional audio on a worker sequence.
class ExportMediaWriter {
 public:
  ExportMediaWriter(base::FilePath output_path, int fps, int frame_count);
  ~ExportMediaWriter();

  ExportMediaWriter(const ExportMediaWriter&) = delete;
  ExportMediaWriter& operator=(const ExportMediaWriter&) = delete;

  static bool IsSupported();

  bool WriteFrame(int frame_index,
                  int64_t timestamp_ns,
                  int width,
                  int height,
                  ExportReadbackBuffer rgba,
                  ExportAudioInputs audio_inputs);
  bool Finish();

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_EXPORT_EXPORT_MEDIA_WRITER_H_
