// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/common/default_log_sink.h"

#include <optional>
#include <string>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/test/scoped_logging_settings.h"
#include "build/build_config.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace lynxtron {

class DefaultLogSinkTest : public testing::Test {
 protected:
  void SetUp() override {
    ::logging::SetMinLogLevel(::logging::LOGGING_INFO);
    ::logging::SetLogMessageHandler(nullptr);
    ::logging::LoggingSettings settings;
    settings.logging_dest = ::logging::LOG_TO_STDERR;
    ASSERT_TRUE(::logging::InitLogging(settings));
    sink_.Initialize({::logging::LOG_TO_STDERR, std::nullopt});

    ASSERT_TRUE(temp_dir_.CreateUniqueTempDir());
    log_path_ = temp_dir_.GetPath().AppendASCII("lynx.log");
    ASSERT_TRUE(base::WriteFile(log_path_, ""));
  }

  std::string ReadLogFile() {
    std::string contents;
    EXPECT_TRUE(base::ReadFileToString(log_path_, &contents));
    return contents;
  }

  ::logging::ScopedLoggingSettings scoped_logging_settings_;
  DefaultLogSink sink_;
  base::ScopedTempDir temp_dir_;
  base::FilePath log_path_;
};

TEST_F(DefaultLogSinkTest, FormatsMessagesAndHandlesNullInputs) {
  LogSink& log_sink = sink_;
  testing::internal::CaptureStderr();
  log_sink.Write(LYNX_LOG_INFO, "tag", "message");
  log_sink.Write(LYNX_LOG_INFO, nullptr, nullptr);
  EXPECT_EQ("[tag] message\n[Lynx] \n", testing::internal::GetCapturedStderr());
}

TEST_F(DefaultLogSinkTest, MapsLynxLevelsToLocalSeverities) {
  const struct {
    ::logging::LogSeverity min_level;
    const char* expected_output;
  } cases[] = {
      {::logging::LOGGING_INFO,
       "[tag] verbose\n[tag] debug\n[tag] info\n[tag] warning\n[tag] error\n"},
      {::logging::LOGGING_WARNING, "[tag] warning\n[tag] error\n"},
      {::logging::LOGGING_ERROR, "[tag] error\n"},
      {::logging::LOGGING_FATAL, ""},
  };
  LogSink& log_sink = sink_;

  for (const auto& test_case : cases) {
    SCOPED_TRACE(test_case.min_level);
    ::logging::SetMinLogLevel(test_case.min_level);

    testing::internal::CaptureStderr();
    log_sink.Write(LYNX_LOG_VERBOSE, "tag", "verbose");
    log_sink.Write(LYNX_LOG_DEBUG, "tag", "debug");
    log_sink.Write(LYNX_LOG_INFO, "tag", "info");
    log_sink.Write(LYNX_LOG_WARNING, "tag", "warning");
    log_sink.Write(LYNX_LOG_ERROR, "tag", "error");
    EXPECT_EQ(test_case.expected_output,
              testing::internal::GetCapturedStderr());
  }
}

TEST_F(DefaultLogSinkTest, RespectsMinimumLogLevel) {
  ::logging::SetMinLogLevel(::logging::LOGGING_ERROR);

  testing::internal::CaptureStderr();
  sink_.Write(LYNX_LOG_INFO, "tag", "info");
  sink_.Write(LYNX_LOG_WARNING, "tag", "warning");
  sink_.Write(LYNX_LOG_ERROR, "tag", "error");
  EXPECT_EQ("[tag] error\n", testing::internal::GetCapturedStderr());
}

TEST_F(DefaultLogSinkTest, DisabledLoggingPreservesErrorFallback) {
  ::logging::LoggingSettings settings;
  settings.logging_dest = ::logging::LOG_NONE;
  ASSERT_TRUE(::logging::InitLogging(settings));
  sink_.Initialize({::logging::LOG_NONE, std::nullopt});

  testing::internal::CaptureStderr();
  sink_.Write(LYNX_LOG_INFO, "tag", "info");
  sink_.Write(LYNX_LOG_WARNING, "tag", "warning");
  sink_.Write(LYNX_LOG_ERROR, "tag", "error");
#if BUILDFLAG(IS_FUCHSIA)
  EXPECT_EQ("", testing::internal::GetCapturedStderr());
#else
  EXPECT_EQ("[tag] error\n", testing::internal::GetCapturedStderr());
#endif
}

TEST_F(DefaultLogSinkTest, AppendsToFileWithoutMirroringInfoToStderr) {
  ASSERT_TRUE(base::WriteFile(log_path_, "existing\n"));
  sink_.Initialize({::logging::LOG_TO_FILE, log_path_});

  testing::internal::CaptureStderr();
  sink_.Write(LYNX_LOG_INFO, "tag", "first");
  sink_.Write(LYNX_LOG_INFO, "tag", "second");
  EXPECT_EQ("", testing::internal::GetCapturedStderr());
  EXPECT_EQ("existing\n[tag] first\n[tag] second\n", ReadLogFile());
}

TEST_F(DefaultLogSinkTest, FileLoggingPreservesErrorFallback) {
  sink_.Initialize({::logging::LOG_TO_FILE, log_path_});

  testing::internal::CaptureStderr();
  sink_.Write(LYNX_LOG_ERROR, "tag", "error");
#if BUILDFLAG(IS_FUCHSIA)
  EXPECT_EQ("", testing::internal::GetCapturedStderr());
#else
  EXPECT_EQ("[tag] error\n", testing::internal::GetCapturedStderr());
#endif
  EXPECT_EQ("[tag] error\n", ReadLogFile());
}

TEST_F(DefaultLogSinkTest, WritesToBothFileAndStderr) {
  sink_.Initialize(
      {::logging::LOG_TO_FILE | ::logging::LOG_TO_STDERR, log_path_});

  testing::internal::CaptureStderr();
  sink_.Write(LYNX_LOG_INFO, "tag", "message");
  EXPECT_EQ("[tag] message\n", testing::internal::GetCapturedStderr());
  EXPECT_EQ("[tag] message\n", ReadLogFile());
}

TEST_F(DefaultLogSinkTest, ReinitializationClearsFilePath) {
  sink_.Initialize({::logging::LOG_TO_FILE, log_path_});
  sink_.Write(LYNX_LOG_INFO, "tag", "first");
  sink_.Initialize({::logging::LOG_TO_FILE, std::nullopt});
  sink_.Write(LYNX_LOG_INFO, "tag", "second");
  EXPECT_EQ("[tag] first\n", ReadLogFile());
}

TEST_F(DefaultLogSinkTest, SystemDebugLoggingDoesNotMirrorErrorsToStderr) {
  sink_.Initialize({::logging::LOG_TO_SYSTEM_DEBUG_LOG, std::nullopt});

  testing::internal::CaptureStderr();
  sink_.Write(LYNX_LOG_ERROR, "tag", "error");
  EXPECT_EQ("", testing::internal::GetCapturedStderr());
}

class DefaultLogSinkDeathTest : public DefaultLogSinkTest {
 protected:
  void SetUp() override {
    DefaultLogSinkTest::SetUp();
    GTEST_FLAG_SET(death_test_style, "threadsafe");
  }
};

TEST_F(DefaultLogSinkDeathTest, WritesFatalBeforeTerminating) {
  ::logging::SetMinLogLevel(::logging::LOGGING_FATAL);
  LogSink& log_sink = sink_;
  EXPECT_DEATH_IF_SUPPORTED(log_sink.Write(LYNX_LOG_FATAL, "tag", "fatal"),
                            "\\[tag\\] fatal");
}

TEST_F(DefaultLogSinkDeathTest, TerminatesOnFatalWhenLoggingDisabled) {
  sink_.Initialize({::logging::LOG_NONE, std::nullopt});
  EXPECT_DEATH_IF_SUPPORTED(sink_.Write(LYNX_LOG_FATAL, "tag", "fatal"), "");
}

}  // namespace lynxtron
