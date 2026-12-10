// Copyright (c) 2021 Slack Technologies, Inc.
// Use of this source code is governed by the MIT license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/common/default_log_sink.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "base/files/file_util.h"
#include "base/immediate_crash.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>
#endif

namespace lynxtron {
namespace {

::logging::LogSeverity ToLogSeverity(lynx_log_level_e level) {
  switch (level) {
    case LYNX_LOG_FATAL:
      return ::logging::LOGGING_FATAL;
    case LYNX_LOG_ERROR:
      return ::logging::LOGGING_ERROR;
    case LYNX_LOG_WARNING:
      return ::logging::LOGGING_WARNING;
    case LYNX_LOG_INFO:
    case LYNX_LOG_DEBUG:
    case LYNX_LOG_VERBOSE:
    default:
      return ::logging::LOGGING_INFO;
  }
}

}  // namespace

DefaultLogSink::DefaultLogSink() = default;
DefaultLogSink::~DefaultLogSink() = default;

void DefaultLogSink::Initialize(const LogSinkSettings& settings) {
  destination_ = settings.destination;
  log_file_path_ = settings.log_file_path;
}

void DefaultLogSink::Write(lynx_log_level_e level,
                           const char* tag,
                           const char* msg) {
  const ::logging::LogSeverity severity = ToLogSeverity(level);
  if (!::logging::ShouldCreateLogMessage(severity) &&
      severity != ::logging::LOGGING_FATAL) {
    return;
  }

  const char* t = tag ? tag : "Lynx";
  const char* m = msg ? msg : "";

  std::string line;
  line.reserve(strlen(t) + strlen(m) + 5);
  line.push_back('[');
  line.append(t);
  line.append("] ");
  line.append(m);
  line.push_back('\n');

#if BUILDFLAG(IS_WIN)
  if ((destination_ & ::logging::LOG_TO_SYSTEM_DEBUG_LOG) != 0) {
    OutputDebugStringA(line.c_str());
  }
#endif

  if (ShouldWriteToStderr(severity)) {
    static_cast<void>(std::fwrite(line.data(), line.size(), 1, stderr));
    std::fflush(stderr);
  }

  if ((destination_ & ::logging::LOG_TO_FILE) != 0 && log_file_path_) {
    base::AutoLock auto_lock(log_file_lock_);
    base::AppendToFile(*log_file_path_, line);
  }

  if (level == LYNX_LOG_FATAL) {
    base::ImmediateCrash();
  }
}

bool DefaultLogSink::ShouldWriteToStderr(
    ::logging::LogSeverity severity) const {
  if ((destination_ & ::logging::LOG_TO_STDERR) != 0) {
    return true;
  }

#if BUILDFLAG(IS_FUCHSIA)
  return false;
#else
  if (severity >= ::logging::LOGGING_ERROR) {
    return (destination_ & ~::logging::LOG_TO_FILE) == ::logging::LOG_NONE;
  }
  return false;
#endif
}

}  // namespace lynxtron
