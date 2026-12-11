// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/common/logging.h"

#include <optional>
#include <string>
#include <vector>

#include "base/command_line.h"
#include "base/files/scoped_temp_dir.h"
#include "base/no_destructor.h"
#include "base/scoped_environment_variable_override.h"
#include "base/test/scoped_logging_settings.h"
#include "shell/common/log_sink.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace {

struct LogMessage {
  lynx_log_level_e level;
  std::optional<std::string> tag;
  std::optional<std::string> message;
};

struct LoggingState {
  int constructions = 0;
  int initializations = 0;
  int callback_registrations = 0;
  lynxtron::LogSinkSettings settings;
  lynx_log_callback_t callback = nullptr;
  lynx_log_level_e minimum_level = LYNX_LOG_INFO;
  std::vector<LogMessage> messages;
};

LoggingState& GetState() {
  static base::NoDestructor<LoggingState> state;
  return *state;
}

class RecordingLogSink : public lynxtron::LogSink {
 public:
  RecordingLogSink() { ++GetState().constructions; }

  void Initialize(const lynxtron::LogSinkSettings& settings) override {
    ++GetState().initializations;
    GetState().settings = settings;
  }

  void Write(lynx_log_level_e level,
             const char* tag,
             const char* message) override {
    GetState().messages.push_back(
        {level, tag ? std::make_optional<std::string>(tag) : std::nullopt,
         message ? std::make_optional<std::string>(message) : std::nullopt});
  }
};

REGISTER_GLOBAL_DELEGATE(lynxtron::kLogSinkDelegateName, RecordingLogSink)

}  // namespace

// Link-time C API fakes capture the production callback without linking Lynx.
void lynx_log_init(lynx_log_callback_t callback) {
  EXPECT_GT(GetState().initializations, GetState().callback_registrations);
  ++GetState().callback_registrations;
  GetState().callback = callback;
}

void lynx_log_set_minimum_level(lynx_log_level_e level) {
  GetState().minimum_level = level;
}

namespace lynxtron {
namespace {

class LoggingTest : public testing::Test {
 protected:
  void SetUp() override {
    ::logging::SetMinLogLevel(::logging::LOGGING_INFO);
    ::logging::SetLogMessageHandler(nullptr);
    GetState().messages.clear();
  }

  base::CommandLine command_line_{base::CommandLine::NO_PROGRAM};
  ::logging::ScopedLoggingSettings scoped_logging_settings_;
  base::ScopedEnvironmentVariableOverride enable_logging_{
      "LYNXTRON_ENABLE_LOGGING"};
  base::ScopedEnvironmentVariableOverride log_file_{"LYNXTRON_LOG_FILE"};
  base::ScopedEnvironmentVariableOverride also_log_to_stderr_{
      "LYNXTRON_ALSO_LOG_TO_STDERR"};
};

TEST_F(LoggingTest, CreatesOneSinkAndInitializesBeforeRegisteringCallback) {
  command_line_.AppendSwitchASCII("enable-logging", "stderr");
  const int initializations = GetState().initializations;
  InitLogging(command_line_, true);
  InitLogging(command_line_, false);

  EXPECT_EQ(1, GetState().constructions);
  EXPECT_EQ(initializations + 2, GetState().initializations);
  EXPECT_EQ(GetState().initializations, GetState().callback_registrations);
  EXPECT_NE(nullptr, GetState().callback);
  EXPECT_EQ(::logging::LOG_TO_SYSTEM_DEBUG_LOG | ::logging::LOG_TO_STDERR,
            GetState().settings.destination);
  EXPECT_FALSE(GetState().settings.log_file_path);
}

TEST_F(LoggingTest, ReinitializesSelectedSinkWithUpdatedSettings) {
  base::ScopedTempDir temp_dir;
  ASSERT_TRUE(temp_dir.CreateUniqueTempDir());
  const auto log_path = temp_dir.GetPath().AppendASCII("lynx.log");
  command_line_.AppendSwitch("enable-logging");
  command_line_.AppendSwitchPath("log-file", log_path);
  InitLogging(command_line_, true);
  EXPECT_EQ(::logging::LOG_TO_FILE, GetState().settings.destination);
  EXPECT_EQ(log_path, GetState().settings.log_file_path);

  base::CommandLine disabled{base::CommandLine::NO_PROGRAM};
  InitLogging(disabled, false);
  EXPECT_EQ(1, GetState().constructions);
  EXPECT_EQ(::logging::LOG_NONE, GetState().settings.destination);
  EXPECT_FALSE(GetState().settings.log_file_path);
}

TEST_F(LoggingTest, DispatchesOriginalLevelsOnlyToRegisteredSink) {
  command_line_.AppendSwitchASCII("enable-logging", "stderr");
  InitLogging(command_line_, true);
  ASSERT_NE(nullptr, GetState().callback);
  constexpr lynx_log_level_e levels[] = {
      LYNX_LOG_VERBOSE, LYNX_LOG_DEBUG, LYNX_LOG_INFO,
      LYNX_LOG_WARNING, LYNX_LOG_ERROR,
  };

  testing::internal::CaptureStderr();
  for (auto level : levels) {
    GetState().callback(level, "tag", "message");
  }
  GetState().callback(LYNX_LOG_INFO, nullptr, nullptr);
  EXPECT_EQ("", testing::internal::GetCapturedStderr());

  const auto& messages = GetState().messages;
  ASSERT_EQ(6u, messages.size());
  for (size_t i = 0; i < 5; ++i) {
    EXPECT_EQ(levels[i], messages[i].level);
    EXPECT_EQ("tag", messages[i].tag);
    EXPECT_EQ("message", messages[i].message);
  }
  EXPECT_FALSE(messages.back().tag);
  EXPECT_FALSE(messages.back().message);
}

TEST_F(LoggingTest, DispatchesFatalWithoutTerminating) {
  InitLogging(command_line_, true);
  ASSERT_NE(nullptr, GetState().callback);
  GetState().callback(LYNX_LOG_FATAL, "tag", "fatal");

  const auto& messages = GetState().messages;
  ASSERT_EQ(1u, messages.size());
  EXPECT_EQ(LYNX_LOG_FATAL, messages[0].level);
  EXPECT_EQ("tag", messages[0].tag);
  EXPECT_EQ("fatal", messages[0].message);
}

TEST_F(LoggingTest, PreservesUpstreamMinimumLevel) {
  command_line_.AppendSwitchASCII("log-level", "2");
  InitLogging(command_line_, true);
  EXPECT_EQ(::logging::LOGGING_ERROR, ::logging::GetMinLogLevel());
  EXPECT_EQ(LYNX_LOG_ERROR, GetState().minimum_level);
}

class LoggingDeathTest : public LoggingTest {
 protected:
  void SetUp() override {
    LoggingTest::SetUp();
    // Re-exec each death test so a repeated/shuffled run cannot inherit the
    // process-lifetime sink created by earlier tests.
    GTEST_FLAG_SET(death_test_style, "threadsafe");
  }
};

TEST_F(LoggingDeathTest, RejectsMissingRegistration) {
  EXPECT_DEATH_IF_SUPPORTED(
      {
        GetGlobalDelegateRegistry().erase(kLogSinkDelegateName);
        InitLogging(command_line_, true);
      },
      "No LogSink factory registered");
}

TEST_F(LoggingDeathTest, RejectsNullFactoryResult) {
  EXPECT_DEATH_IF_SUPPORTED(
      {
        auto& registry = GetGlobalDelegateRegistry();
        registry.erase(kLogSinkDelegateName);
        RegisterGlobalDelegate(kLogSinkDelegateName, []() { return nullptr; });
        InitLogging(command_line_, true);
      },
      "LogSink factory returned null");
}

}  // namespace
}  // namespace lynxtron
