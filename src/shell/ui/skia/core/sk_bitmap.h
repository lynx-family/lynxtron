// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_UI_SKIA_CORE_SK_BITMAP_H_
#define LYNXTRON_SHELL_UI_SKIA_CORE_SK_BITMAP_H_

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>

#include "base/process/memory.h"
#include "skia/core/sk_color.h"
#include "skia/core/sk_types.h"

enum SkAlphaType : int {
  kUnknown_SkAlphaType,
  kOpaque_SkAlphaType,
  kPremul_SkAlphaType,
  kUnpremul_SkAlphaType,
};

enum SkColorType : int {
  kUnknown_SkColorType,
  kAlpha_8_SkColorType,
  kRGBA_8888_SkColorType,
  kBGRA_8888_SkColorType,
  kGray_8_SkColorType,
#if SK_B32_SHIFT == 0
  kN32_SkColorType = kBGRA_8888_SkColorType,
#else
  kN32_SkColorType = kRGBA_8888_SkColorType,
#endif
};

inline constexpr int SkColorTypeBytesPerPixel(SkColorType ct) {
  switch (ct) {
    case kAlpha_8_SkColorType:
    case kGray_8_SkColorType:
      return 1;
    case kRGBA_8888_SkColorType:
    case kBGRA_8888_SkColorType:
      return 4;
    case kUnknown_SkColorType:
    default:
      return 0;
  }
}

class SkImageInfo {
 public:
  SkImageInfo() = default;

  static SkImageInfo Make(int width,
                          int height,
                          SkColorType ct,
                          SkAlphaType at) {
    return SkImageInfo(width, height, ct, at);
  }

  static SkImageInfo MakeN32(int width, int height, SkAlphaType at) {
    return SkImageInfo(width, height, kN32_SkColorType, at);
  }

  static SkImageInfo MakeN32Premul(int width, int height) {
    return SkImageInfo(width, height, kN32_SkColorType, kPremul_SkAlphaType);
  }

  static SkImageInfo MakeN32Premul(SkISize dimensions) {
    return MakeN32Premul(dimensions.width(), dimensions.height());
  }

  int width() const { return width_; }
  int height() const { return height_; }
  SkISize dimensions() const { return SkISize::Make(width_, height_); }
  SkColorType colorType() const { return color_type_; }
  SkAlphaType alphaType() const { return alpha_type_; }

  bool isEmpty() const { return width_ <= 0 || height_ <= 0; }
  bool isOpaque() const { return alpha_type_ == kOpaque_SkAlphaType; }

  int bytesPerPixel() const { return SkColorTypeBytesPerPixel(color_type_); }

  size_t minRowBytes() const {
    if (width_ <= 0) {
      return 0;
    }
    uint64_t min_rb =
        static_cast<uint64_t>(width_) * static_cast<uint64_t>(bytesPerPixel());
    if (min_rb > static_cast<uint64_t>(std::numeric_limits<int32_t>::max())) {
      return 0;
    }
    return static_cast<size_t>(min_rb);
  }

  size_t computeByteSize(size_t row_bytes) const {
    if (height_ <= 0 || width_ <= 0) {
      return 0;
    }
    const uint64_t last_row =
        static_cast<uint64_t>(width_) * static_cast<uint64_t>(bytesPerPixel());
    constexpr uint64_t kMaxSigned32 =
        static_cast<uint64_t>(std::numeric_limits<int32_t>::max());
    if (last_row > kMaxSigned32) {
      return std::numeric_limits<size_t>::max();
    }
    const uint64_t prev_rows = static_cast<uint64_t>(height_ - 1);
    if (prev_rows > 0 && row_bytes > kMaxSigned32 / prev_rows) {
      return std::numeric_limits<size_t>::max();
    }
    const uint64_t total =
        prev_rows * static_cast<uint64_t>(row_bytes) + last_row;
    if (total > kMaxSigned32) {
      return std::numeric_limits<size_t>::max();
    }
    return static_cast<size_t>(total);
  }

  size_t computeMinByteSize() const { return computeByteSize(minRowBytes()); }

  SkImageInfo makeWH(int new_width, int new_height) const {
    return SkImageInfo(new_width, new_height, color_type_, alpha_type_);
  }

  SkImageInfo makeColorType(SkColorType new_ct) const {
    return SkImageInfo(width_, height_, new_ct, alpha_type_);
  }

  SkImageInfo makeAlphaType(SkAlphaType new_at) const {
    return SkImageInfo(width_, height_, color_type_, new_at);
  }

  bool operator==(const SkImageInfo& other) const {
    return width_ == other.width_ && height_ == other.height_ &&
           color_type_ == other.color_type_ && alpha_type_ == other.alpha_type_;
  }
  bool operator!=(const SkImageInfo& other) const { return !(*this == other); }

 private:
  SkImageInfo(int width, int height, SkColorType ct, SkAlphaType at)
      : width_(width), height_(height), color_type_(ct), alpha_type_(at) {}

  int width_ = 0;
  int height_ = 0;
  SkColorType color_type_ = kUnknown_SkColorType;
  SkAlphaType alpha_type_ = kUnknown_SkAlphaType;
};

class SkPixmap {
 public:
  SkPixmap() = default;
  SkPixmap(const SkImageInfo& info, const void* addr, size_t row_bytes)
      : info_(info), addr_(addr), row_bytes_(row_bytes) {}

  const SkImageInfo& info() const { return info_; }
  int width() const { return info_.width(); }
  int height() const { return info_.height(); }
  SkISize dimensions() const { return info_.dimensions(); }
  SkColorType colorType() const { return info_.colorType(); }
  SkAlphaType alphaType() const { return info_.alphaType(); }
  bool isOpaque() const { return info_.isOpaque(); }
  size_t rowBytes() const { return row_bytes_; }

  const void* addr() const { return addr_; }
  void* writable_addr() const { return const_cast<void*>(addr_); }

  const void* addr(int x, int y) const {
    if (!addr_) {
      return nullptr;
    }
    return static_cast<const uint8_t*>(addr_) +
           static_cast<size_t>(y) * row_bytes_ +
           static_cast<size_t>(x) * static_cast<size_t>(info_.bytesPerPixel());
  }

  const uint32_t* addr32(int x, int y) const {
    return static_cast<const uint32_t*>(addr(x, y));
  }

 private:
  SkImageInfo info_;
  const void* addr_ = nullptr;
  size_t row_bytes_ = 0;
};

class SkBitmap {
 public:
  class Allocator {
   public:
    virtual ~Allocator() = default;
  };

  SkBitmap() = default;
  SkBitmap(const SkBitmap& other) = default;
  SkBitmap(SkBitmap&& other) noexcept = default;
  SkBitmap& operator=(const SkBitmap& other) = default;
  SkBitmap& operator=(SkBitmap&& other) noexcept = default;
  ~SkBitmap() = default;

  const SkImageInfo& info() const { return info_; }
  int width() const { return info_.width(); }
  int height() const { return info_.height(); }
  SkISize dimensions() const { return info_.dimensions(); }
  SkColorType colorType() const { return info_.colorType(); }
  SkAlphaType alphaType() const { return info_.alphaType(); }
  size_t rowBytes() const { return row_bytes_; }
  bool isOpaque() const { return info_.isOpaque(); }

  bool isNull() const { return !storage_ || !storage_->pixels; }
  bool empty() const { return info_.isEmpty(); }
  bool drawsNothing() const { return empty() || isNull(); }
  bool readyToDraw() const { return !drawsNothing(); }

  void reset();

  bool setInfo(const SkImageInfo& info, size_t row_bytes = 0);
  bool setAlphaType(SkAlphaType alpha_type);

  bool tryAllocPixels(Allocator* allocator = nullptr);
  void allocPixels();
  bool tryAllocPixels(const SkImageInfo& info);
  void allocPixels(const SkImageInfo& info);
  bool tryAllocN32Pixels(int width, int height, bool is_opaque = false);
  void allocN32Pixels(int width, int height, bool is_opaque = false);

  void setImmutable();
  bool isImmutable() const;

  void* getPixels() const {
    return storage_ ? storage_->pixels.get() : nullptr;
  }

  void* getAddr(int x, int y) const {
    void* base = getPixels();
    if (!base) {
      return nullptr;
    }
    return static_cast<uint8_t*>(base) + static_cast<size_t>(y) * row_bytes_ +
           static_cast<size_t>(x) * static_cast<size_t>(info_.bytesPerPixel());
  }

  uint32_t* getAddr32(int x, int y) const {
    return static_cast<uint32_t*>(getAddr(x, y));
  }

  size_t computeByteSize() const { return info_.computeByteSize(row_bytes_); }

  void eraseARGB(U8CPU a, U8CPU r, U8CPU g, U8CPU b) const;
  void eraseColor(SkColor c) const;

  SkColor getColor(int x, int y) const;

  bool peekPixels(SkPixmap* pixmap) const;
  SkPixmap pixmap() const;

  bool writePixels(const SkPixmap& src, int dst_x = 0, int dst_y = 0);
  bool readPixels(const SkImageInfo& dst_info,
                  void* dst_pixels,
                  size_t dst_row_bytes,
                  int src_x = 0,
                  int src_y = 0) const;

  bool extractSubset(SkBitmap* dst, const SkIRect& subset) const;

 private:
  struct PixelStorage {
    PixelStorage() = default;
    PixelStorage(const PixelStorage&) = delete;
    PixelStorage& operator=(const PixelStorage&) = delete;
    PixelStorage(PixelStorage&&) = delete;
    PixelStorage& operator=(PixelStorage&&) = delete;
    ~PixelStorage() = default;

    std::unique_ptr<uint8_t, base::UncheckedFreeDeleter> pixels;
    size_t size = 0;
    bool immutable = false;
  };

  SkImageInfo info_;
  size_t row_bytes_ = 0;
  std::shared_ptr<PixelStorage> storage_;
};

#endif  // LYNXTRON_SHELL_UI_SKIA_CORE_SK_BITMAP_H_
