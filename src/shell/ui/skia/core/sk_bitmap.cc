// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "skia/core/sk_bitmap.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>

#include "base/check.h"
#include "base/numerics/checked_math.h"
#include "base/process/memory.h"

namespace {

bool Is32BitColorType(SkColorType ct) {
  return ct == kRGBA_8888_SkColorType || ct == kBGRA_8888_SkColorType;
}

void UnpackPixel32(const uint8_t* src,
                   SkColorType ct,
                   SkAlphaType at,
                   uint8_t* r,
                   uint8_t* g,
                   uint8_t* b,
                   uint8_t* a) {
  uint8_t c0 = src[0];
  uint8_t c1 = src[1];
  uint8_t c2 = src[2];
  uint8_t c3 = src[3];

  uint8_t sr = (ct == kBGRA_8888_SkColorType) ? c2 : c0;
  uint8_t sg = c1;
  uint8_t sb = (ct == kBGRA_8888_SkColorType) ? c0 : c2;
  uint8_t sa = (at == kOpaque_SkAlphaType) ? 255 : c3;

  if (at == kPremul_SkAlphaType) {
    SkColor unpremul =
        SkUnPreMultiply::PMColorToColor(SkPackARGB32NoCheck(sa, sr, sg, sb));
    sr = static_cast<uint8_t>(SkColorGetR(unpremul));
    sg = static_cast<uint8_t>(SkColorGetG(unpremul));
    sb = static_cast<uint8_t>(SkColorGetB(unpremul));
  }

  *r = sr;
  *g = sg;
  *b = sb;
  *a = sa;
}

void PackPixel32(uint8_t* dst,
                 SkColorType ct,
                 SkAlphaType at,
                 uint8_t r,
                 uint8_t g,
                 uint8_t b,
                 uint8_t a) {
  if (at == kOpaque_SkAlphaType) {
    a = 255;
  } else if (at == kPremul_SkAlphaType && a != 255) {
    r = static_cast<uint8_t>(SkMulDiv255Round(r, a));
    g = static_cast<uint8_t>(SkMulDiv255Round(g, a));
    b = static_cast<uint8_t>(SkMulDiv255Round(b, a));
  }

  if (ct == kBGRA_8888_SkColorType) {
    dst[0] = b;
    dst[1] = g;
    dst[2] = r;
    dst[3] = a;
  } else {
    dst[0] = r;
    dst[1] = g;
    dst[2] = b;
    dst[3] = a;
  }
}

void ConvertRow32(const uint8_t* src,
                  SkColorType src_ct,
                  SkAlphaType src_at,
                  uint8_t* dst,
                  SkColorType dst_ct,
                  SkAlphaType dst_at,
                  int width) {
  if (src_ct == dst_ct &&
      (src_at == dst_at ||
       (src_at == kOpaque_SkAlphaType && dst_at != kUnknown_SkAlphaType))) {
    std::memcpy(dst, src, static_cast<size_t>(width) * 4);
    if (src_at == kOpaque_SkAlphaType || dst_at == kOpaque_SkAlphaType) {
      for (int x = 0; x < width; ++x) {
        dst[x * 4 + 3] = 255;
      }
    }
    return;
  }

  for (int x = 0; x < width; ++x) {
    uint8_t r, g, b, a;
    UnpackPixel32(src + x * 4, src_ct, src_at, &r, &g, &b, &a);
    PackPixel32(dst + x * 4, dst_ct, dst_at, r, g, b, a);
  }
}

bool CopyPixelsRect(const SkImageInfo& src_info,
                    const void* src_pixels,
                    size_t src_row_bytes,
                    int src_x,
                    int src_y,
                    const SkImageInfo& dst_info,
                    void* dst_pixels,
                    size_t dst_row_bytes,
                    int dst_x,
                    int dst_y,
                    int width,
                    int height) {
  if (width <= 0 || height <= 0 || !src_pixels || !dst_pixels) {
    return false;
  }
  const int src_bpp = src_info.bytesPerPixel();
  const int dst_bpp = dst_info.bytesPerPixel();
  if (src_bpp <= 0 || dst_bpp <= 0) {
    return false;
  }

  const auto* src_base = static_cast<const uint8_t*>(src_pixels);
  auto* dst_base = static_cast<uint8_t*>(dst_pixels);

  if (Is32BitColorType(src_info.colorType()) &&
      Is32BitColorType(dst_info.colorType())) {
    for (int y = 0; y < height; ++y) {
      const uint8_t* srow = src_base +
                            static_cast<size_t>(src_y + y) * src_row_bytes +
                            static_cast<size_t>(src_x) * 4u;
      uint8_t* drow = dst_base +
                      static_cast<size_t>(dst_y + y) * dst_row_bytes +
                      static_cast<size_t>(dst_x) * 4u;
      ConvertRow32(srow, src_info.colorType(), src_info.alphaType(), drow,
                   dst_info.colorType(), dst_info.alphaType(), width);
    }
    return true;
  }

  if (src_info.colorType() == dst_info.colorType()) {
    const size_t bpp = static_cast<size_t>(src_bpp);
    const size_t copy_bytes = static_cast<size_t>(width) * bpp;
    for (int y = 0; y < height; ++y) {
      const uint8_t* srow = src_base +
                            static_cast<size_t>(src_y + y) * src_row_bytes +
                            static_cast<size_t>(src_x) * bpp;
      uint8_t* drow = dst_base +
                      static_cast<size_t>(dst_y + y) * dst_row_bytes +
                      static_cast<size_t>(dst_x) * bpp;
      std::memcpy(drow, srow, copy_bytes);
    }
    return true;
  }

  return false;
}

}  // namespace

void SkBitmap::reset() {
  info_ = SkImageInfo();
  row_bytes_ = 0;
  storage_.reset();
}

bool SkBitmap::setInfo(const SkImageInfo& info, size_t row_bytes) {
  if (info.width() < 0 || info.height() < 0) {
    reset();
    return false;
  }
  const int bpp = info.bytesPerPixel();
  const size_t min_rb = info.minRowBytes();
  if (!info.isEmpty() && bpp > 0 && min_rb == 0) {
    reset();
    return false;
  }
  if (row_bytes == 0) {
    row_bytes = min_rb;
  } else if (row_bytes < min_rb ||
             (bpp > 0 && (row_bytes % static_cast<size_t>(bpp)) != 0)) {
    reset();
    return false;
  }
  if (info.computeByteSize(row_bytes) == std::numeric_limits<size_t>::max()) {
    reset();
    return false;
  }
  info_ = info;
  row_bytes_ = row_bytes;
  storage_.reset();
  return true;
}

bool SkBitmap::setAlphaType(SkAlphaType alpha_type) {
  if (alpha_type == kUnknown_SkAlphaType) {
    return false;
  }
  info_ = info_.makeAlphaType(alpha_type);
  return true;
}

bool SkBitmap::tryAllocPixels(Allocator* /*allocator*/) {
  if (info_.isEmpty() || info_.bytesPerPixel() == 0) {
    storage_.reset();
    return false;
  }
  if (row_bytes_ == 0) {
    row_bytes_ = info_.minRowBytes();
  }
  const int bpp = info_.bytesPerPixel();
  const size_t byte_size = info_.computeByteSize(row_bytes_);
  if (row_bytes_ == 0 || (row_bytes_ % static_cast<size_t>(bpp)) != 0 ||
      byte_size == 0 || byte_size == std::numeric_limits<size_t>::max()) {
    storage_.reset();
    return false;
  }
  size_t total_bytes = 0;
  if (!base::CheckMul(row_bytes_, static_cast<size_t>(info_.height()))
           .AssignIfValid(&total_bytes) ||
      total_bytes == 0 ||
      total_bytes > static_cast<size_t>(std::numeric_limits<int32_t>::max())) {
    storage_.reset();
    return false;
  }
  void* mem = nullptr;
  if (!base::UncheckedCalloc(1, total_bytes, &mem) || !mem) {
    storage_.reset();
    return false;
  }
  auto storage = std::make_shared<PixelStorage>();
  storage->pixels.reset(static_cast<uint8_t*>(mem));
  storage->size = total_bytes;
  storage_ = std::move(storage);
  return true;
}

void SkBitmap::allocPixels() {
  CHECK(tryAllocPixels());
}

bool SkBitmap::tryAllocPixels(const SkImageInfo& info) {
  if (!setInfo(info)) {
    return false;
  }
  return tryAllocPixels();
}

void SkBitmap::allocPixels(const SkImageInfo& info) {
  CHECK(tryAllocPixels(info));
}

bool SkBitmap::tryAllocN32Pixels(int width, int height, bool is_opaque) {
  return tryAllocPixels(SkImageInfo::MakeN32(
      width, height, is_opaque ? kOpaque_SkAlphaType : kPremul_SkAlphaType));
}

void SkBitmap::allocN32Pixels(int width, int height, bool is_opaque) {
  CHECK(tryAllocN32Pixels(width, height, is_opaque));
}

void SkBitmap::setImmutable() {
  if (storage_) {
    storage_->immutable = true;
  }
}

bool SkBitmap::isImmutable() const {
  return storage_ ? storage_->immutable : false;
}

void SkBitmap::eraseARGB(U8CPU a, U8CPU r, U8CPU g, U8CPU b) const {
  if (drawsNothing() || !Is32BitColorType(info_.colorType())) {
    return;
  }
  uint8_t pixel_bytes[4];
  PackPixel32(pixel_bytes, info_.colorType(), info_.alphaType(),
              static_cast<uint8_t>(r), static_cast<uint8_t>(g),
              static_cast<uint8_t>(b), static_cast<uint8_t>(a));
  uint32_t packed = 0;
  std::memcpy(&packed, pixel_bytes, sizeof(packed));
  for (int y = 0; y < info_.height(); ++y) {
    uint32_t* row = getAddr32(0, y);
    std::fill_n(row, info_.width(), packed);
  }
}

void SkBitmap::eraseColor(SkColor c) const {
  eraseARGB(SkColorGetA(c), SkColorGetR(c), SkColorGetG(c), SkColorGetB(c));
}

SkColor SkBitmap::getColor(int x, int y) const {
  if (drawsNothing() || x < 0 || y < 0 || x >= info_.width() ||
      y >= info_.height()) {
    return SK_ColorTRANSPARENT;
  }
  if (Is32BitColorType(info_.colorType())) {
    const auto* p = static_cast<const uint8_t*>(getAddr(x, y));
    uint8_t r, g, b, a;
    UnpackPixel32(p, info_.colorType(), info_.alphaType(), &r, &g, &b, &a);
    return SkColorSetARGB(a, r, g, b);
  }
  if (info_.colorType() == kAlpha_8_SkColorType) {
    uint8_t a = *static_cast<const uint8_t*>(getAddr(x, y));
    return SkColorSetARGB(a, 0, 0, 0);
  }
  if (info_.colorType() == kGray_8_SkColorType) {
    uint8_t v = *static_cast<const uint8_t*>(getAddr(x, y));
    return SkColorSetARGB(255, v, v, v);
  }
  return SK_ColorTRANSPARENT;
}

bool SkBitmap::peekPixels(SkPixmap* pixmap) const {
  if (drawsNothing()) {
    return false;
  }
  if (pixmap) {
    *pixmap = SkPixmap(info_, getPixels(), row_bytes_);
  }
  return true;
}

SkPixmap SkBitmap::pixmap() const {
  return drawsNothing() ? SkPixmap() : SkPixmap(info_, getPixels(), row_bytes_);
}

bool SkBitmap::writePixels(const SkPixmap& src, int dst_x, int dst_y) {
  const size_t min_row_bytes = src.info().minRowBytes();
  if (drawsNothing() || !src.addr() || src.info().isEmpty() ||
      min_row_bytes == 0 || src.rowBytes() < min_row_bytes ||
      dst_x == std::numeric_limits<int>::min() ||
      dst_y == std::numeric_limits<int>::min()) {
    return false;
  }
  SkIRect src_rect = SkIRect::MakeXYWH(dst_x, dst_y, src.width(), src.height());
  SkIRect dst_bounds = SkIRect::MakeWH(width(), height());
  SkIRect clipped;
  if (!clipped.intersect(src_rect, dst_bounds)) {
    return false;
  }

  return CopyPixelsRect(src.info(), src.addr(), src.rowBytes(),
                        clipped.x() - dst_x, clipped.y() - dst_y, info_,
                        getPixels(), row_bytes_, clipped.x(), clipped.y(),
                        clipped.width(), clipped.height());
}

bool SkBitmap::readPixels(const SkImageInfo& dst_info,
                          void* dst_pixels,
                          size_t dst_row_bytes,
                          int src_x,
                          int src_y) const {
  if (drawsNothing() || !dst_pixels || dst_info.isEmpty() ||
      dst_info.minRowBytes() == 0 || dst_row_bytes < dst_info.minRowBytes() ||
      src_x == std::numeric_limits<int>::min() ||
      src_y == std::numeric_limits<int>::min()) {
    return false;
  }

  SkIRect req_rect =
      SkIRect::MakeXYWH(src_x, src_y, dst_info.width(), dst_info.height());
  SkIRect src_bounds = SkIRect::MakeWH(width(), height());
  SkIRect clipped;
  if (!clipped.intersect(req_rect, src_bounds)) {
    return false;
  }

  return CopyPixelsRect(info_, getPixels(), row_bytes_, clipped.x(),
                        clipped.y(), dst_info, dst_pixels, dst_row_bytes,
                        clipped.x() - src_x, clipped.y() - src_y,
                        clipped.width(), clipped.height());
}

bool SkBitmap::extractSubset(SkBitmap* dst, const SkIRect& subset) const {
  if (!dst || drawsNothing()) {
    return false;
  }
  SkIRect clipped;
  if (!clipped.intersect(subset, SkIRect::MakeWH(width(), height()))) {
    return false;
  }

  SkBitmap result;
  if (!result.tryAllocPixels(info_.makeWH(clipped.width(), clipped.height()))) {
    return false;
  }

  const size_t copy_bytes = static_cast<size_t>(clipped.width()) *
                            static_cast<size_t>(info_.bytesPerPixel());
  for (int y = 0; y < clipped.height(); ++y) {
    std::memcpy(result.getAddr(0, y), getAddr(clipped.x(), clipped.y() + y),
                copy_bytes);
  }
  if (isImmutable()) {
    result.setImmutable();
  }
  *dst = std::move(result);
  return true;
}
