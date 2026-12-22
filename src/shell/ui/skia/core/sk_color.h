// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_UI_SKIA_CORE_SK_COLOR_H_
#define LYNXTRON_SHELL_UI_SKIA_CORE_SK_COLOR_H_

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "skia/core/sk_types.h"

using SkAlpha = uint8_t;
using SkColor = uint32_t;
using SkPMColor = uint32_t;

inline constexpr SkColor SkColorSetARGB(U8CPU a, U8CPU r, U8CPU g, U8CPU b) {
  return (static_cast<SkColor>(a & 0xFF) << 24) |
         (static_cast<SkColor>(r & 0xFF) << 16) |
         (static_cast<SkColor>(g & 0xFF) << 8) |
         (static_cast<SkColor>(b & 0xFF) << 0);
}

inline constexpr SkColor SkColorSetRGB(U8CPU r, U8CPU g, U8CPU b) {
  return SkColorSetARGB(0xFF, r, g, b);
}

inline constexpr U8CPU SkColorGetA(SkColor color) {
  return (color >> 24) & 0xFF;
}
inline constexpr U8CPU SkColorGetR(SkColor color) {
  return (color >> 16) & 0xFF;
}
inline constexpr U8CPU SkColorGetG(SkColor color) {
  return (color >> 8) & 0xFF;
}
inline constexpr U8CPU SkColorGetB(SkColor color) {
  return (color >> 0) & 0xFF;
}

inline constexpr SkColor SkColorSetA(SkColor c, U8CPU a) {
  return (c & 0x00FFFFFFu) | (static_cast<SkColor>(a & 0xFF) << 24);
}

inline constexpr SkAlpha SK_AlphaTRANSPARENT = 0x00;
inline constexpr SkAlpha SK_AlphaOPAQUE = 0xFF;

inline constexpr SkColor SK_ColorTRANSPARENT =
    SkColorSetARGB(0x00, 0x00, 0x00, 0x00);
inline constexpr SkColor SK_ColorBLACK = SkColorSetARGB(0xFF, 0x00, 0x00, 0x00);
inline constexpr SkColor SK_ColorDKGRAY =
    SkColorSetARGB(0xFF, 0x44, 0x44, 0x44);
inline constexpr SkColor SK_ColorGRAY = SkColorSetARGB(0xFF, 0x88, 0x88, 0x88);
inline constexpr SkColor SK_ColorLTGRAY =
    SkColorSetARGB(0xFF, 0xCC, 0xCC, 0xCC);
inline constexpr SkColor SK_ColorWHITE = SkColorSetARGB(0xFF, 0xFF, 0xFF, 0xFF);
inline constexpr SkColor SK_ColorRED = SkColorSetARGB(0xFF, 0xFF, 0x00, 0x00);
inline constexpr SkColor SK_ColorGREEN = SkColorSetARGB(0xFF, 0x00, 0xFF, 0x00);
inline constexpr SkColor SK_ColorBLUE = SkColorSetARGB(0xFF, 0x00, 0x00, 0xFF);
inline constexpr SkColor SK_ColorYELLOW =
    SkColorSetARGB(0xFF, 0xFF, 0xFF, 0x00);
inline constexpr SkColor SK_ColorCYAN = SkColorSetARGB(0xFF, 0x00, 0xFF, 0xFF);
inline constexpr SkColor SK_ColorMAGENTA =
    SkColorSetARGB(0xFF, 0xFF, 0x00, 0xFF);

struct SkColor4f {
  float fR = 0.0f;
  float fG = 0.0f;
  float fB = 0.0f;
  float fA = 0.0f;

  static constexpr SkColor4f FromColor(SkColor c) {
    return {SkColorGetR(c) / 255.0f, SkColorGetG(c) / 255.0f,
            SkColorGetB(c) / 255.0f, SkColorGetA(c) / 255.0f};
  }

  SkColor toSkColor() const {
    auto to_u8 = [](float v) -> U8CPU {
      float clamped = std::clamp(v, 0.0f, 1.0f);
      return static_cast<U8CPU>(std::floor(clamped * 255.0f + 0.5f));
    };
    return SkColorSetARGB(to_u8(fA), to_u8(fR), to_u8(fG), to_u8(fB));
  }

  constexpr bool operator==(const SkColor4f& other) const {
    return fR == other.fR && fG == other.fG && fB == other.fB && fA == other.fA;
  }
  constexpr bool operator!=(const SkColor4f& other) const {
    return !(*this == other);
  }
};

// Packed native N32 (premultiplied) pixel helpers.
inline constexpr uint32_t SkGetPackedA32(SkPMColor packed) {
  return (packed >> SK_A32_SHIFT) & 0xFF;
}
inline constexpr uint32_t SkGetPackedR32(SkPMColor packed) {
  return (packed >> SK_R32_SHIFT) & 0xFF;
}
inline constexpr uint32_t SkGetPackedG32(SkPMColor packed) {
  return (packed >> SK_G32_SHIFT) & 0xFF;
}
inline constexpr uint32_t SkGetPackedB32(SkPMColor packed) {
  return (packed >> SK_B32_SHIFT) & 0xFF;
}

inline constexpr SkPMColor SkPackARGB32NoCheck(U8CPU a,
                                               U8CPU r,
                                               U8CPU g,
                                               U8CPU b) {
  return (static_cast<SkPMColor>(a & 0xFF) << SK_A32_SHIFT) |
         (static_cast<SkPMColor>(r & 0xFF) << SK_R32_SHIFT) |
         (static_cast<SkPMColor>(g & 0xFF) << SK_G32_SHIFT) |
         (static_cast<SkPMColor>(b & 0xFF) << SK_B32_SHIFT);
}

inline constexpr SkPMColor SkPackARGB32(U8CPU a, U8CPU r, U8CPU g, U8CPU b) {
  return SkPackARGB32NoCheck(a, r, g, b);
}

inline constexpr U8CPU SkMulDiv255Round(U8CPU a, U8CPU b) {
  unsigned prod = (a * b) + 128;
  return (prod + (prod >> 8)) >> 8;
}

inline constexpr SkPMColor SkPreMultiplyARGB(U8CPU a,
                                             U8CPU r,
                                             U8CPU g,
                                             U8CPU b) {
  if (a != 255) {
    r = SkMulDiv255Round(r, a);
    g = SkMulDiv255Round(g, a);
    b = SkMulDiv255Round(b, a);
  }
  return SkPackARGB32(a, r, g, b);
}

inline constexpr SkPMColor SkPreMultiplyColor(SkColor c) {
  return SkPreMultiplyARGB(SkColorGetA(c), SkColorGetR(c), SkColorGetG(c),
                           SkColorGetB(c));
}

class SkUnPreMultiply {
 public:
  static SkColor PMColorToColor(SkPMColor c) {
    U8CPU a = SkGetPackedA32(c);
    U8CPU r = SkGetPackedR32(c);
    U8CPU g = SkGetPackedG32(c);
    U8CPU b = SkGetPackedB32(c);
    if (a == 0) {
      return 0;
    }
    if (a == 255) {
      return SkColorSetARGB(255, r, g, b);
    }
    auto unpremul = [a](U8CPU v) -> U8CPU {
      unsigned res = (v * 255u + (a >> 1)) / a;
      return res > 255u ? 255u : res;
    };
    return SkColorSetARGB(a, unpremul(r), unpremul(g), unpremul(b));
  }
};

#endif  // LYNXTRON_SHELL_UI_SKIA_CORE_SK_COLOR_H_
