// Copyright 2006-2008 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "skia/ext/skia_utils_win.h"

#include <windows.h>

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "base/check_op.h"
#include "base/numerics/checked_math.h"
#include "base/win/scoped_hglobal.h"

namespace {

void CreateBitmapHeaderWithColorDepth(LONG width,
                                      LONG height,
                                      WORD color_depth,
                                      BITMAPINFOHEADER* hdr) {
  hdr->biSize = sizeof(BITMAPINFOHEADER);
  hdr->biWidth = width;
  hdr->biHeight = -height;  // Minus means top-down bitmap.
  hdr->biPlanes = 1;
  hdr->biBitCount = color_depth;
  hdr->biCompression = BI_RGB;  // No compression.
  hdr->biSizeImage = 0;
  hdr->biXPelsPerMeter = 1;
  hdr->biYPelsPerMeter = 1;
  hdr->biClrUsed = 0;
  hdr->biClrImportant = 0;
}

void CreateBitmapV5HeaderForARGB8888(LONG width,
                                     LONG height,
                                     BITMAPV5HEADER* hdr) {
  memset(hdr, 0, sizeof(BITMAPV5HEADER));
  hdr->bV5Size = sizeof(BITMAPV5HEADER);
  hdr->bV5Width = width;
  // If height is positive this means that the image will be bottom-up.
  hdr->bV5Height = height;
  hdr->bV5Planes = 1;
  hdr->bV5BitCount = 32;
  hdr->bV5Compression = BI_RGB;
  hdr->bV5AlphaMask = 0xff000000;
  hdr->bV5CSType = LCS_WINDOWS_COLOR_SPACE;
  hdr->bV5Intent = LCS_GM_IMAGES;
  hdr->bV5ClrUsed = 0;
  hdr->bV5ClrImportant = 0;
  hdr->bV5ProfileData = 0;
}

}  // namespace

namespace skia {

SkColor COLORREFToSkColor(COLORREF color) {
#ifndef _MSC_VER
  return SkColorSetRGB(GetRValue(color), GetGValue(color), GetBValue(color));
#else
  // ARGB = 0xFF000000 | ((0BGR -> RGB0) >> 8)
  return 0xFF000000u | (_byteswap_ulong(color) >> 8);
#endif
}

COLORREF SkColorToCOLORREF(SkColor color) {
#ifndef _MSC_VER
  return RGB(SkColorGetR(color), SkColorGetG(color), SkColorGetB(color));
#else
  // 0BGR = ((ARGB -> BGRA) >> 8)
  return (_byteswap_ulong(color) >> 8);
#endif
}

void CreateBitmapHeaderForN32SkBitmap(const SkBitmap& bitmap,
                                      BITMAPINFOHEADER* hdr) {
  CHECK_EQ(bitmap.colorType(), kN32_SkColorType);
  CHECK_EQ(4, bitmap.info().bytesPerPixel());
  CHECK_EQ(bitmap.rowBytes(), bitmap.width() * static_cast<size_t>(4));
  CreateBitmapHeaderWithColorDepth(bitmap.width(), bitmap.height(), 32, hdr);
}

HGLOBAL CreateDIBV5ImageDataFromN32SkBitmap(const SkBitmap& bitmap) {
  CHECK_EQ(bitmap.colorType(), kN32_SkColorType);
  CHECK_EQ(4, bitmap.info().bytesPerPixel());
  CHECK_EQ(bitmap.rowBytes(), bitmap.width() * static_cast<size_t>(4));

  const auto* src_pixels = static_cast<const uint8_t*>(bitmap.getPixels());
  if (!src_pixels) {
    return nullptr;
  }

  int width = bitmap.width();
  int height = bitmap.height();
  size_t total_bytes = 0;
  constexpr size_t bpp = 4;
  if (!base::CheckAdd(sizeof(BITMAPV5HEADER),
                      base::CheckMul(height, base::CheckMul(width, bpp)))
           .AssignIfValid(&total_bytes)) {
    return nullptr;
  }

  HGLOBAL hglobal = ::GlobalAlloc(GHND, total_bytes);
  if (hglobal == nullptr) {
    return nullptr;
  }

  base::win::ScopedHGlobal<BITMAPV5HEADER*> header(hglobal);
  if (!header.data()) {
    ::GlobalFree(hglobal);
    return nullptr;
  }

  CreateBitmapV5HeaderForARGB8888(width, height, header.data());
  auto* dst_pixels =
      reinterpret_cast<uint8_t*>(header.data()) + sizeof(BITMAPV5HEADER);

  // Store bottom-up (positive bV5Height) by flipping scanlines vertically.
  const size_t row_bytes = bitmap.rowBytes();
  for (int line = 0; line < height; ++line) {
    size_t flipped_line_index = static_cast<size_t>(height - 1 - line);
    memcpy(dst_pixels + (row_bytes * flipped_line_index),
           src_pixels + (row_bytes * static_cast<size_t>(line)), row_bytes);
  }
  return hglobal;
}

}  // namespace skia
