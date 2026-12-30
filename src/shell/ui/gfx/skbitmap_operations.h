// Copyright (c) 2012 The Chromium Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_UI_GFX_SKBITMAP_OPERATIONS_H_
#define LYNXTRON_SHELL_UI_GFX_SKBITMAP_OPERATIONS_H_

#include "ui/gfx/color_utils.h"

class SkBitmap;

class SkBitmapOperations {
 public:
  // Shift a bitmap's HSL values. The shift values are in the range of 0-1,
  // with the option to specify -1 for 'no change'. The shift values are
  // defined as:
  // hsl_shift[0] (hue): The absolute hue value for the image - 0 and 1 map
  //    to 0 and 360 on the hue color wheel (red).
  // hsl_shift[1] (saturation): A saturation shift for the image, with the
  //    following key values:
  //    0 = remove all color.
  //    0.5 = leave unchanged.
  //    1 = fully saturate the image.
  // hsl_shift[2] (lightness): A lightness shift for the image, with the
  //    following key values:
  //    0 = remove all lightness (make all pixels black).
  //    0.5 = leave unchanged.
  //    1 = full lightness (make all pixels white).
  static SkBitmap CreateHSLShiftedBitmap(const SkBitmap& bitmap,
                                         const color_utils::HSL& hsl_shift);

  // Unpremultiplies all pixels in |bitmap|.
  static SkBitmap UnPreMultiply(const SkBitmap& bitmap);

 private:
  SkBitmapOperations();  // Class for scoping only.
};

#endif  // LYNXTRON_SHELL_UI_GFX_SKBITMAP_OPERATIONS_H_
