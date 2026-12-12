// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/api/lynx_view/windowless_manager.h"

#include "shell/api/lynx_view/default_windowless_manager.h"

namespace lynxtron {

std::unique_ptr<WindowlessManager> CreateExportWindowlessManager();

std::unique_ptr<WindowlessManager> WindowlessManager::CreateWindowlessManager(
    WindowlessMode mode) {
  switch (mode) {
    case WindowlessMode::kNormal:
      return std::make_unique<DefaultWindowlessManager>();
    case WindowlessMode::kExport:
      return CreateExportWindowlessManager();
  }
  return nullptr;
}

}  // namespace lynxtron
