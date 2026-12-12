// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <stdlib.h>

#include "shell/app/library_main.h"

int main(int argc, char* argv[]) {
  // Set the native EGL platform before ANGLE initializes.
  setenv("EGL_PLATFORM", "surfaceless", 0);
  if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) {
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 0);
    setenv("GALLIUM_DRIVER", "llvmpipe", 0);
  }
  return LynxtronMain(argc, argv);
}
