// Copyright 2016 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in src/shell/ui/skia/skcms/LICENSE.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_UI_SKIA_CORE_SK_COLOR_SPACE_H_
#define LYNXTRON_SHELL_UI_SKIA_CORE_SK_COLOR_SPACE_H_

#include "skia/core/sk_types.h"
#include "skia/skcms/skcms.h"

struct SkColorSpacePrimaries {
  float fRX;
  float fRY;
  float fGX;
  float fGY;
  float fBX;
  float fBY;
  float fWX;
  float fWY;

  bool toXYZD50(skcms_Matrix3x3* toXYZD50) const;
};

namespace SkNamedTransferFn {

static constexpr skcms_TransferFunction kSRGB = {
    2.4f,
    static_cast<float>(1.0 / 1.055),
    static_cast<float>(0.055 / 1.055),
    static_cast<float>(1.0 / 12.92),
    0.04045f,
    0.0f,
    0.0f,
};

static constexpr skcms_TransferFunction k2Dot2 = {
    2.2f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
};

static constexpr skcms_TransferFunction kLinear = {
    1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
};

static constexpr skcms_TransferFunction kRec2020 = {
    2.22222f, 0.909672f, 0.0903276f, 0.222222f, 0.0812429f, 0.0f, 0.0f,
};

static constexpr skcms_TransferFunction kPQ = {
    -2.0f,
    static_cast<float>(-107.0 / 128.0),
    1.0f,
    static_cast<float>(32.0 / 2523.0),
    static_cast<float>(2413.0 / 128.0),
    static_cast<float>(-2392.0 / 128.0),
    static_cast<float>(8192.0 / 1305.0),
};

static constexpr skcms_TransferFunction kHLG = {
    -3.0f,       2.0f,        2.0f, static_cast<float>(1.0 / 0.17883277),
    0.28466892f, 0.55991073f, 0.0f,
};

}  // namespace SkNamedTransferFn

namespace SkNamedGamut {

static constexpr float kFixedToFloat = 1.0f / 65536.0f;

static constexpr skcms_Matrix3x3 kSRGB = {{
    {0x6FA2 * kFixedToFloat, 0x6299 * kFixedToFloat, 0x24A0 * kFixedToFloat},
    {0x38F5 * kFixedToFloat, 0xB785 * kFixedToFloat, 0x0F84 * kFixedToFloat},
    {0x0390 * kFixedToFloat, 0x18DA * kFixedToFloat, 0xB6CF * kFixedToFloat},
}};

static constexpr skcms_Matrix3x3 kAdobeRGB = {{
    {0x9c18 * kFixedToFloat, 0x348d * kFixedToFloat, 0x2631 * kFixedToFloat},
    {0x4fa5 * kFixedToFloat, 0xa02c * kFixedToFloat, 0x102f * kFixedToFloat},
    {0x04fc * kFixedToFloat, 0x0f95 * kFixedToFloat, 0xbe9c * kFixedToFloat},
}};

static constexpr skcms_Matrix3x3 kDisplayP3 = {{
    {0.515102f, 0.291965f, 0.157153f},
    {0.241182f, 0.692236f, 0.0665819f},
    {-0.00104941f, 0.0418818f, 0.784378f},
}};

static constexpr skcms_Matrix3x3 kRec2020 = {{
    {0.673459f, 0.165661f, 0.125100f},
    {0.279033f, 0.675338f, 0.0456288f},
    {-0.00193139f, 0.0299794f, 0.797162f},
}};

static constexpr skcms_Matrix3x3 kXYZ = {{
    {1.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 1.0f},
}};

}  // namespace SkNamedGamut

namespace skia {

// Validates whether an skcms_ICCProfile can represent a parametric RGB color
// space (matching SkColorSpace::Make + gammaCloseToSRGB semantics).
bool ValidateICCProfile(const skcms_ICCProfile& profile,
                        bool* gamma_close_to_srgb);

}  // namespace skia

#endif  // LYNXTRON_SHELL_UI_SKIA_CORE_SK_COLOR_SPACE_H_
