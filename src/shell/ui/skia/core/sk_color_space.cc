// Copyright 2016 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in src/shell/ui/skia/skcms/LICENSE.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "skia/core/sk_color_space.h"

#include <cmath>
#include <cstring>

namespace {

inline bool TransferFnAlmostEqual(float a, float b) {
  return std::fabs(a - b) < 0.001f;
}

inline bool IsAlmostSRGB(const skcms_TransferFunction& coeffs) {
  return TransferFnAlmostEqual(SkNamedTransferFn::kSRGB.a, coeffs.a) &&
         TransferFnAlmostEqual(SkNamedTransferFn::kSRGB.b, coeffs.b) &&
         TransferFnAlmostEqual(SkNamedTransferFn::kSRGB.c, coeffs.c) &&
         TransferFnAlmostEqual(SkNamedTransferFn::kSRGB.d, coeffs.d) &&
         TransferFnAlmostEqual(SkNamedTransferFn::kSRGB.e, coeffs.e) &&
         TransferFnAlmostEqual(SkNamedTransferFn::kSRGB.f, coeffs.f) &&
         TransferFnAlmostEqual(SkNamedTransferFn::kSRGB.g, coeffs.g);
}

}  // namespace

bool SkColorSpacePrimaries::toXYZD50(skcms_Matrix3x3* toXYZ_D50) const {
  return skcms_PrimariesToXYZD50(fRX, fRY, fGX, fGY, fBX, fBY, fWX, fWY,
                                 toXYZ_D50);
}

namespace skia {

bool ValidateICCProfile(const skcms_ICCProfile& profile,
                        bool* gamma_close_to_srgb) {
  if (gamma_close_to_srgb) {
    *gamma_close_to_srgb = false;
  }
  if (!profile.has_toXYZD50 || !profile.has_trc) {
    return false;
  }
  if (skcms_ApproximatelyEqualProfiles(&profile, skcms_sRGB_profile())) {
    if (gamma_close_to_srgb) {
      *gamma_close_to_srgb = true;
    }
    return true;
  }

  skcms_Matrix3x3 inv;
  if (!skcms_Matrix3x3_invert(&profile.toXYZD50, &inv)) {
    return false;
  }

  const skcms_Curve* trc = profile.trc;
  if (trc[0].table_entries != 0 || trc[1].table_entries != 0 ||
      trc[2].table_entries != 0 ||
      std::memcmp(&trc[0].parametric, &trc[1].parametric,
                  sizeof(trc[0].parametric)) != 0 ||
      std::memcmp(&trc[0].parametric, &trc[2].parametric,
                  sizeof(trc[0].parametric)) != 0) {
    if (skcms_TRCs_AreApproximateInverse(
            &profile, skcms_sRGB_Inverse_TransferFunction())) {
      if (gamma_close_to_srgb) {
        *gamma_close_to_srgb = true;
      }
      return true;
    }
    return false;
  }

  if (skcms_TransferFunction_getType(&trc[0].parametric) ==
      skcms_TFType_Invalid) {
    return false;
  }

  if (gamma_close_to_srgb) {
    *gamma_close_to_srgb = IsAlmostSRGB(trc[0].parametric);
  }
  return true;
}

}  // namespace skia
