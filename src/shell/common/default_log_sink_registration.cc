// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/common/default_log_sink.h"

namespace lynxtron {

REGISTER_GLOBAL_DELEGATE(kLogSinkDelegateName, DefaultLogSink)

}  // namespace lynxtron
