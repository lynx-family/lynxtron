// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "base/command_line.h"
#include "base/scoped_environment_variable_override.h"
#include "base/test/scoped_logging_settings.h"
#include "shell/common/log_sink.h"
#include "shell/common/logging.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {
lynx_log_callback_t g_log_callback = nullptr;
}  // namespace

void lynx_log_init(lynx_log_callback_t callback) {
  g_log_callback = callback;
}

void lynx_log_set_minimum_level(lynx_log_level_e) {}

namespace lynxtron {

TEST(DefaultLogSinkRegistrationTest, CreatesAndConfiguresLocalOutput) {
  ::logging::ScopedLoggingSettings scoped_logging_settings;
  ::logging::SetMinLogLevel(::logging::LOGGING_INFO);
  ::logging::SetLogMessageHandler(nullptr);
  const auto& registry = GetGlobalDelegateRegistry();
  const auto it = registry.find(kLogSinkDelegateName);
  ASSERT_NE(it, registry.end());
  auto delegate = it->second.CreateDelegate();
  ASSERT_TRUE(delegate);
  auto* sink = static_cast<LogSink*>(delegate.get());
  sink->Initialize({::logging::LOG_TO_STDERR, std::nullopt});

  testing::internal::CaptureStderr();
  sink->Write(LYNX_LOG_INFO, "tag", "registered local output");
  EXPECT_EQ("[tag] registered local output\n",
            testing::internal::GetCapturedStderr());
}

TEST(DefaultLogSinkRegistrationTest, CallbackUsesRegisteredLocalOutput) {
  ::logging::ScopedLoggingSettings scoped_logging_settings;
  base::ScopedEnvironmentVariableOverride log_file("LYNXTRON_LOG_FILE");
  ::logging::SetMinLogLevel(::logging::LOGGING_INFO);
  ::logging::SetLogMessageHandler(nullptr);
  base::CommandLine command_line{base::CommandLine::NO_PROGRAM};
  command_line.AppendSwitchASCII("enable-logging", "stderr");
  InitLogging(command_line, true);
  ASSERT_NE(nullptr, g_log_callback);

  testing::internal::CaptureStderr();
  g_log_callback(LYNX_LOG_INFO, "tag", "callback local output");
  EXPECT_EQ("[tag] callback local output\n",
            testing::internal::GetCapturedStderr());
}

TEST(DefaultLogSinkRegistrationDeathTest,
     CallbackWritesFatalBeforeTerminating) {
  ::logging::ScopedLoggingSettings scoped_logging_settings;
  base::ScopedEnvironmentVariableOverride log_file("LYNXTRON_LOG_FILE");
  ::logging::SetMinLogLevel(::logging::LOGGING_INFO);
  ::logging::SetLogMessageHandler(nullptr);
  GTEST_FLAG_SET(death_test_style, "threadsafe");
  base::CommandLine command_line{base::CommandLine::NO_PROGRAM};
  command_line.AppendSwitchASCII("enable-logging", "stderr");
  InitLogging(command_line, true);
  ASSERT_NE(nullptr, g_log_callback);

  EXPECT_DEATH_IF_SUPPORTED(
      g_log_callback(LYNX_LOG_FATAL, "tag", "callback fatal"),
      "\\[tag\\] callback fatal");
}

}  // namespace lynxtron
