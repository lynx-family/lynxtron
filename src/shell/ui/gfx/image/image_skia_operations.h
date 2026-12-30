// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_UI_GFX_IMAGE_IMAGE_SKIA_OPERATIONS_H_
#define LYNXTRON_SHELL_UI_GFX_IMAGE_IMAGE_SKIA_OPERATIONS_H_

#include "ui/gfx/color_utils.h"
#include "ui/gfx/skbitmap_operations.h"
#include "ui/skia/ext/image_operations.h"

namespace gfx {
class ImageSkia;
class Rect;
class Size;

class ImageSkiaOperations {
 public:
  // Shift an image's HSL values.
  static ImageSkia CreateHSLShiftedImage(const gfx::ImageSkia& image,
                                         const color_utils::HSL& hsl_shift);

  // Returns an image which is a subset of |image| with bounds |subset_bounds|.
  static ImageSkia ExtractSubset(const gfx::ImageSkia& image,
                                 const gfx::Rect& subset_bounds);

  // Creates an image by resizing |source| to given |target_dip_size|.
  static ImageSkia CreateResizedImage(
      const ImageSkia& source,
      skia::ImageOperations::ResizeMethod method,
      const Size& target_dip_size);

 private:
  ImageSkiaOperations();  // Class for scoping only.
};

}  // namespace gfx

#endif  // LYNXTRON_SHELL_UI_GFX_IMAGE_IMAGE_SKIA_OPERATIONS_H_
