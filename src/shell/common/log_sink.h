// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_COMMON_LOG_SINK_H_
#define LYNXTRON_SHELL_COMMON_LOG_SINK_H_

#include <optional>

#include "base/files/file_path.h"
#include "base/logging.h"
#include "lynx/platform/embedder/public/capi/lynx_log_capi.h"
#include "shell/common/global_delegate_registry.h"

namespace lynxtron {

inline constexpr char kLogSinkDelegateName[] = "LogSink";

struct LogSinkSettings {
  ::logging::LoggingDestination destination = ::logging::LOG_NONE;
  std::optional<base::FilePath> log_file_path;
};

// Common contract for the build-selected log destination. Each build must link
// exactly one factory registered under kLogSinkDelegateName. The logging
// pipeline creates and retains that sink before registering the Lynx callback.
class LogSink : public GlobalDelegate {
 public:
  ~LogSink() override = default;

  // Applies local-output settings before registering the Lynx callback. May be
  // called again during logging reinitialization, but not concurrently with
  // Write(). Backends that do not use local output may ignore these settings;
  // their service initialization remains separate.
  virtual void Initialize(const LogSinkSettings& settings) = 0;

  // Receives the original Lynx level, including VERBOSE and DEBUG.
  // Implementations are responsible for filtering their own destination;
  // upstream Lynx filtering still applies.
  //
  // Called synchronously on the logging thread, potentially concurrently from
  // multiple threads. tag and message may be null and are borrowed for this
  // call only; asynchronous implementations must copy them before returning.
  //
  // Implementations must not log back through Lynx, including on write
  // failures. An unavailable destination should be skipped silently. Each
  // implementation owns its fatal termination policy; the logging pipeline
  // does not terminate the process after Write() returns.
  virtual void Write(lynx_log_level_e level,
                     const char* tag,
                     const char* message) = 0;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_COMMON_LOG_SINK_H_
