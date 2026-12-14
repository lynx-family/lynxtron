// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_COMMON_DEFAULT_LOG_SINK_H_
#define LYNXTRON_SHELL_COMMON_DEFAULT_LOG_SINK_H_

#include <optional>

#include "base/files/file_path.h"
#include "base/logging.h"
#include "base/synchronization/lock.h"
#include "shell/common/log_sink.h"

namespace lynxtron {

// Writes Lynx callback logs to the configured local destinations.
class DefaultLogSink : public LogSink {
 public:
  DefaultLogSink();
  ~DefaultLogSink() override;

  DefaultLogSink(const DefaultLogSink&) = delete;
  DefaultLogSink& operator=(const DefaultLogSink&) = delete;

  void Initialize(const LogSinkSettings& settings) override;

  // Writes synchronously, then terminates the process for fatal messages.
  void Write(lynx_log_level_e level, const char* tag, const char* msg) override;

 private:
  bool ShouldWriteToStderr(::logging::LogSeverity severity) const;

  ::logging::LoggingDestination destination_ = ::logging::LOG_NONE;
  std::optional<base::FilePath> log_file_path_;
  base::Lock log_file_lock_;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_COMMON_DEFAULT_LOG_SINK_H_
