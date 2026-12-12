// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_API_LYNX_VIEW_DEFAULT_WINDOWLESS_MANAGER_H_
#define LYNXTRON_SHELL_API_LYNX_VIEW_DEFAULT_WINDOWLESS_MANAGER_H_

#include <memory>

#include "shell/api/lynx_view/windowless_manager.h"

namespace lynxtron {

class DefaultWindowlessManager final : public WindowlessManager {
 public:
  DefaultWindowlessManager();

  std::shared_ptr<lynx::pub::LynxWindowlessRenderer> renderer() const override {
    return renderer_;
  }

 private:
  std::shared_ptr<lynx::pub::LynxWindowlessRenderer> renderer_;
};

}  // namespace lynxtron

#endif  // LYNXTRON_SHELL_API_LYNX_VIEW_DEFAULT_WINDOWLESS_MANAGER_H_
