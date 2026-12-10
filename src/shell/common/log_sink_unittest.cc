// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/common/log_sink.h"

#include <memory>
#include <type_traits>

#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace lynxtron {
namespace {

static_assert(std::is_abstract_v<LogSink>);
static_assert(std::is_base_of_v<GlobalDelegate, LogSink>);
static_assert(std::has_virtual_destructor_v<LogSink>);

class MockLogSink : public LogSink {
 public:
  MOCK_METHOD(void, Initialize, (const LogSinkSettings& settings), (override));
  MOCK_METHOD(void,
              Write,
              (lynx_log_level_e level, const char* tag, const char* message),
              (override));
};

TEST(LogSinkTest, InitializesThroughSharedInterface) {
  testing::StrictMock<MockLogSink> sink;
  LogSink& log_sink = sink;
  LogSinkSettings settings;
  settings.destination = ::logging::LOG_TO_FILE;
  settings.log_file_path = base::FilePath(FILE_PATH_LITERAL("lynx.log"));
  EXPECT_CALL(sink, Initialize(testing::Ref(settings)));
  log_sink.Initialize(settings);
}

TEST(LogSinkTest, AcceptsOriginalLynxLevels) {
  testing::StrictMock<MockLogSink> sink;
  LogSink& log_sink = sink;
  constexpr lynx_log_level_e levels[] = {
      LYNX_LOG_VERBOSE, LYNX_LOG_DEBUG, LYNX_LOG_INFO,
      LYNX_LOG_WARNING, LYNX_LOG_ERROR, LYNX_LOG_FATAL,
  };

  for (auto level : levels) {
    EXPECT_CALL(sink,
                Write(level, testing::StrEq("tag"), testing::StrEq("message")));
    log_sink.Write(level, "tag", "message");
  }
}

TEST(LogSinkTest, SupportsGlobalDelegateFactoryAndNullInputs) {
  GlobalDelegateRegistry factory(
      []() { return std::make_unique<testing::StrictMock<MockLogSink>>(); });
  std::unique_ptr<GlobalDelegate> delegate = factory.CreateDelegate();
  ASSERT_TRUE(delegate);

  auto* sink = static_cast<MockLogSink*>(delegate.get());
  EXPECT_CALL(*sink, Write(LYNX_LOG_DEBUG, nullptr, nullptr));
  LogSink& log_sink = *sink;
  log_sink.Write(LYNX_LOG_DEBUG, nullptr, nullptr);
}

}  // namespace
}  // namespace lynxtron
