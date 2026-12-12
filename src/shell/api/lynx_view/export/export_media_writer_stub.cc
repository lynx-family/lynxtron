// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/export/export_media_writer.h"

namespace lynxtron {

class ExportMediaWriter::Impl {};

ExportMediaWriter::ExportMediaWriter(base::FilePath, int, int) {}

ExportMediaWriter::~ExportMediaWriter() = default;

bool ExportMediaWriter::IsSupported() {
  return false;
}

bool ExportMediaWriter::WriteFrame(int,
                                   int64_t,
                                   int,
                                   int,
                                   ExportReadbackBuffer,
                                   ExportAudioInputs) {
  return false;
}

bool ExportMediaWriter::Finish() {
  return false;
}

}  // namespace lynxtron
