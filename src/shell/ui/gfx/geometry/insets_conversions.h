// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef LYNXTRON_SHELL_UI_GFX_GEOMETRY_INSETS_CONVERSIONS_H_
#define LYNXTRON_SHELL_UI_GFX_GEOMETRY_INSETS_CONVERSIONS_H_

namespace gfx {
class Insets;
class InsetsF;

// Returns an Insets with each component from the input InsetsF floored.
Insets ToFlooredInsets(const InsetsF& insets);

// Returns an Insets with each component from the input InsetsF ceiled.
Insets ToCeiledInsets(const InsetsF& insets);

// Returns a Point with each component from the input PointF rounded.
Insets ToRoundedInsets(const InsetsF& insets);

}  // namespace gfx

#endif  // LYNXTRON_SHELL_UI_GFX_GEOMETRY_INSETS_CONVERSIONS_H_
