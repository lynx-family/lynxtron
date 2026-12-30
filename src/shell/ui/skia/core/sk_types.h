// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_UI_SKIA_CORE_SK_TYPES_H_
#define LYNXTRON_SHELL_UI_SKIA_CORE_SK_TYPES_H_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "base/check.h"
#include "build/build_config.h"

#ifndef SK_API
#define SK_API
#endif

#ifndef SK_RESTRICT
#if defined(_MSC_VER)
#define SK_RESTRICT __restrict
#else
#define SK_RESTRICT __restrict__
#endif
#endif

#ifndef SK_ALWAYS_INLINE
#if defined(_MSC_VER)
#define SK_ALWAYS_INLINE __forceinline
#else
#define SK_ALWAYS_INLINE __attribute__((always_inline)) inline
#endif
#endif

#ifndef SK_CPU_LENDIAN
#define SK_CPU_LENDIAN
#endif

// Match Skia's native 32-bit pixel channel shifts per platform:
// - Windows & Linux: BGRA_8888 (B=0, G=8, R=16, A=24)
// - macOS / iOS:     RGBA_8888 (R=0, G=8, B=16, A=24)
#if !defined(SK_R32_SHIFT)
#if BUILDFLAG(IS_WIN) || BUILDFLAG(IS_LINUX)
#define SK_R32_SHIFT 16
#else
#define SK_R32_SHIFT 0
#endif
#endif

#if !defined(SK_B32_SHIFT)
#define SK_B32_SHIFT (16 - SK_R32_SHIFT)
#endif

#if !defined(SK_G32_SHIFT)
#define SK_G32_SHIFT 8
#endif

#if !defined(SK_A32_SHIFT)
#define SK_A32_SHIFT 24
#endif

#ifndef SkASSERT
#define SkASSERT(cond) DCHECK(cond)
#endif

#ifndef SkDEBUGCODE
#if DCHECK_IS_ON()
#define SkDEBUGCODE(...) __VA_ARGS__
#else
#define SkDEBUGCODE(...)
#endif
#endif

using U8CPU = unsigned;
using SkScalar = float;

inline constexpr SkScalar SkIntToScalar(int x) {
  return static_cast<SkScalar>(x);
}
inline constexpr SkScalar SkFloatToScalar(float x) {
  return x;
}
inline int SkScalarRoundToInt(SkScalar x) {
  return static_cast<int>(std::floor(x + 0.5f));
}

struct SkISize {
  int32_t fWidth = 0;
  int32_t fHeight = 0;

  static constexpr SkISize Make(int32_t w, int32_t h) { return {w, h}; }
  static constexpr SkISize MakeEmpty() { return {0, 0}; }

  constexpr int32_t width() const { return fWidth; }
  constexpr int32_t height() const { return fHeight; }
  constexpr bool isEmpty() const { return fWidth <= 0 || fHeight <= 0; }
  constexpr bool isZero() const { return fWidth == 0 && fHeight == 0; }

  constexpr bool operator==(const SkISize& other) const {
    return fWidth == other.fWidth && fHeight == other.fHeight;
  }
  constexpr bool operator!=(const SkISize& other) const {
    return !(*this == other);
  }
};

struct SkIRect {
  int32_t fLeft = 0;
  int32_t fTop = 0;
  int32_t fRight = 0;
  int32_t fBottom = 0;

  static constexpr SkIRect MakeEmpty() { return {0, 0, 0, 0}; }
  static constexpr SkIRect MakeWH(int32_t w, int32_t h) { return {0, 0, w, h}; }
  static constexpr int32_t SatAdd32(int32_t a, int32_t b) {
    int64_t sum = static_cast<int64_t>(a) + static_cast<int64_t>(b);
    if (sum > std::numeric_limits<int32_t>::max()) {
      return std::numeric_limits<int32_t>::max();
    }
    if (sum < std::numeric_limits<int32_t>::min()) {
      return std::numeric_limits<int32_t>::min();
    }
    return static_cast<int32_t>(sum);
  }

  static constexpr SkIRect MakeXYWH(int32_t x,
                                    int32_t y,
                                    int32_t w,
                                    int32_t h) {
    return {x, y, SatAdd32(x, w), SatAdd32(y, h)};
  }
  static constexpr SkIRect MakeLTRB(int32_t l,
                                    int32_t t,
                                    int32_t r,
                                    int32_t b) {
    return {l, t, r, b};
  }

  constexpr int32_t left() const { return fLeft; }
  constexpr int32_t top() const { return fTop; }
  constexpr int32_t right() const { return fRight; }
  constexpr int32_t bottom() const { return fBottom; }
  constexpr int32_t x() const { return fLeft; }
  constexpr int32_t y() const { return fTop; }
  constexpr int32_t width() const { return fRight - fLeft; }
  constexpr int32_t height() const { return fBottom - fTop; }
  constexpr bool isEmpty() const { return fLeft >= fRight || fTop >= fBottom; }

  constexpr bool contains(const SkIRect& r) const {
    return !r.isEmpty() && !isEmpty() && fLeft <= r.fLeft && fTop <= r.fTop &&
           fRight >= r.fRight && fBottom >= r.fBottom;
  }

  bool intersect(const SkIRect& a, const SkIRect& b) {
    int32_t l = std::max(a.fLeft, b.fLeft);
    int32_t t = std::max(a.fTop, b.fTop);
    int32_t r = std::min(a.fRight, b.fRight);
    int32_t bt = std::min(a.fBottom, b.fBottom);
    if (l < r && t < bt) {
      fLeft = l;
      fTop = t;
      fRight = r;
      fBottom = bt;
      return true;
    }
    return false;
  }

  constexpr bool operator==(const SkIRect& other) const {
    return fLeft == other.fLeft && fTop == other.fTop &&
           fRight == other.fRight && fBottom == other.fBottom;
  }
  constexpr bool operator!=(const SkIRect& other) const {
    return !(*this == other);
  }
};

#endif  // LYNXTRON_SHELL_UI_SKIA_CORE_SK_TYPES_H_
