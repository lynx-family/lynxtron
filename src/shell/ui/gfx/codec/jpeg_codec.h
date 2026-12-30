// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_UI_GFX_CODEC_JPEG_CODEC_H_
#define LYNXTRON_SHELL_UI_GFX_CODEC_JPEG_CODEC_H_

#include <stddef.h>

#include <memory>
#include <vector>

#include "ui/gfx/codec/codec_export.h"

class SkBitmap;

namespace gfx {

// Interface for encoding/decoding JPEG data using libjpeg-turbo.
class CODEC_EXPORT JPEGCodec {
 public:
  enum ColorFormat {
    // 4 bytes per pixel, in RGBA order in mem regardless of endianness.
    FORMAT_RGBA,

    // 4 bytes per pixel, in BGRA order in mem regardless of endianness.
    // This is the default Windows DIB order.
    FORMAT_BGRA,

    // 4 bytes per pixel, platform N32 order (BGRA on Win/Linux, RGBA on macOS).
    FORMAT_SkBitmap
  };

  // Encodes the 'input' bitmap. The encoded JPEG data will be written into
  // the supplied vector and true will be returned on success.
  // quality: an integer in the range 0-100, where 100 is the highest quality.
  static bool Encode(const SkBitmap& input,
                     int quality,
                     std::vector<unsigned char>* output);

  // Decodes the JPEG data contained in input of length input_size. The
  // decoded data will be placed in *output with the dimensions in *w and *h
  // on success (returns true).
  static bool Decode(const unsigned char* input,
                     size_t input_size,
                     ColorFormat format,
                     std::vector<unsigned char>* output,
                     int* w,
                     int* h);

  // Decodes the JPEG data contained in input of length input_size. If
  // successful, an SkBitmap is created and returned.
  static std::unique_ptr<SkBitmap> Decode(const unsigned char* input,
                                          size_t input_size);
};

}  // namespace gfx

#endif  // LYNXTRON_SHELL_UI_GFX_CODEC_JPEG_CODEC_H_
