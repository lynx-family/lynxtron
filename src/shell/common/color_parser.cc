// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Named CSS color table derived from Skia's src/utils/SkParseColor.cpp:
// Copyright 2006 The Android Open Source Project
// Use of this source code is governed by a BSD-style license that can be
// found in src/shell/ui/skia/skcms/LICENSE.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "shell/common/color_parser.h"

#include <stdint.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "base/containers/contains.h"
#include "base/notimplemented.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "third_party/re2/src/re2/re2.h"
#include "ui/gfx/color_utils.h"

namespace content {
namespace {

struct NamedColor {
  const char* name;
  uint8_t r;
  uint8_t g;
  uint8_t b;
};

// Sorted alphabetically for binary search (W3C CSS Color Module Level 3).
constexpr NamedColor kNamedColors[] = {
    {"aliceblue", 0xf0, 0xf8, 0xff},
    {"antiquewhite", 0xfa, 0xeb, 0xd7},
    {"aqua", 0x00, 0xff, 0xff},
    {"aquamarine", 0x7f, 0xff, 0xd4},
    {"azure", 0xf0, 0xff, 0xff},
    {"beige", 0xf5, 0xf5, 0xdc},
    {"bisque", 0xff, 0xe4, 0xc4},
    {"black", 0x00, 0x00, 0x00},
    {"blanchedalmond", 0xff, 0xeb, 0xcd},
    {"blue", 0x00, 0x00, 0xff},
    {"blueviolet", 0x8a, 0x2b, 0xe2},
    {"brown", 0xa5, 0x2a, 0x2a},
    {"burlywood", 0xde, 0xb8, 0x87},
    {"cadetblue", 0x5f, 0x9e, 0xa0},
    {"chartreuse", 0x7f, 0xff, 0x00},
    {"chocolate", 0xd2, 0x69, 0x1e},
    {"coral", 0xff, 0x7f, 0x50},
    {"cornflowerblue", 0x64, 0x95, 0xed},
    {"cornsilk", 0xff, 0xf8, 0xdc},
    {"crimson", 0xdc, 0x14, 0x3c},
    {"cyan", 0x00, 0xff, 0xff},
    {"darkblue", 0x00, 0x00, 0x8b},
    {"darkcyan", 0x00, 0x8b, 0x8b},
    {"darkgoldenrod", 0xb8, 0x86, 0x0b},
    {"darkgray", 0xa9, 0xa9, 0xa9},
    {"darkgreen", 0x00, 0x64, 0x00},
    {"darkkhaki", 0xbd, 0xb7, 0x6b},
    {"darkmagenta", 0x8b, 0x00, 0x8b},
    {"darkolivegreen", 0x55, 0x6b, 0x2f},
    {"darkorange", 0xff, 0x8c, 0x00},
    {"darkorchid", 0x99, 0x32, 0xcc},
    {"darkred", 0x8b, 0x00, 0x00},
    {"darksalmon", 0xe9, 0x96, 0x7a},
    {"darkseagreen", 0x8f, 0xbc, 0x8f},
    {"darkslateblue", 0x48, 0x3d, 0x8b},
    {"darkslategray", 0x2f, 0x4f, 0x4f},
    {"darkturquoise", 0x00, 0xce, 0xd1},
    {"darkviolet", 0x94, 0x00, 0xd3},
    {"deeppink", 0xff, 0x14, 0x93},
    {"deepskyblue", 0x00, 0xbf, 0xff},
    {"dimgray", 0x69, 0x69, 0x69},
    {"dodgerblue", 0x1e, 0x90, 0xff},
    {"firebrick", 0xb2, 0x22, 0x22},
    {"floralwhite", 0xff, 0xfa, 0xf0},
    {"forestgreen", 0x22, 0x8b, 0x22},
    {"fuchsia", 0xff, 0x00, 0xff},
    {"gainsboro", 0xdc, 0xdc, 0xdc},
    {"ghostwhite", 0xf8, 0xf8, 0xff},
    {"gold", 0xff, 0xd7, 0x00},
    {"goldenrod", 0xda, 0xa5, 0x20},
    {"gray", 0x80, 0x80, 0x80},
    {"green", 0x00, 0x80, 0x00},
    {"greenyellow", 0xad, 0xff, 0x2f},
    {"honeydew", 0xf0, 0xff, 0xf0},
    {"hotpink", 0xff, 0x69, 0xb4},
    {"indianred", 0xcd, 0x5c, 0x5c},
    {"indigo", 0x4b, 0x00, 0x82},
    {"ivory", 0xff, 0xff, 0xf0},
    {"khaki", 0xf0, 0xe6, 0x8c},
    {"lavender", 0xe6, 0xe6, 0xfa},
    {"lavenderblush", 0xff, 0xf0, 0xf5},
    {"lawngreen", 0x7c, 0xfc, 0x00},
    {"lemonchiffon", 0xff, 0xfa, 0xcd},
    {"lightblue", 0xad, 0xd8, 0xe6},
    {"lightcoral", 0xf0, 0x80, 0x80},
    {"lightcyan", 0xe0, 0xff, 0xff},
    {"lightgoldenrodyellow", 0xfa, 0xfa, 0xd2},
    {"lightgreen", 0x90, 0xee, 0x90},
    {"lightgrey", 0xd3, 0xd3, 0xd3},
    {"lightpink", 0xff, 0xb6, 0xc1},
    {"lightsalmon", 0xff, 0xa0, 0x7a},
    {"lightseagreen", 0x20, 0xb2, 0xaa},
    {"lightskyblue", 0x87, 0xce, 0xfa},
    {"lightslategray", 0x77, 0x88, 0x99},
    {"lightsteelblue", 0xb0, 0xc4, 0xde},
    {"lightyellow", 0xff, 0xff, 0xe0},
    {"lime", 0x00, 0xff, 0x00},
    {"limegreen", 0x32, 0xcd, 0x32},
    {"linen", 0xfa, 0xf0, 0xe6},
    {"magenta", 0xff, 0x00, 0xff},
    {"maroon", 0x80, 0x00, 0x00},
    {"mediumaquamarine", 0x66, 0xcd, 0xaa},
    {"mediumblue", 0x00, 0x00, 0xcd},
    {"mediumorchid", 0xba, 0x55, 0xd3},
    {"mediumpurple", 0x93, 0x70, 0xdb},
    {"mediumseagreen", 0x3c, 0xb3, 0x71},
    {"mediumslateblue", 0x7b, 0x68, 0xee},
    {"mediumspringgreen", 0x00, 0xfa, 0x9a},
    {"mediumturquoise", 0x48, 0xd1, 0xcc},
    {"mediumvioletred", 0xc7, 0x15, 0x85},
    {"midnightblue", 0x19, 0x19, 0x70},
    {"mintcream", 0xf5, 0xff, 0xfa},
    {"mistyrose", 0xff, 0xe4, 0xe1},
    {"moccasin", 0xff, 0xe4, 0xb5},
    {"navajowhite", 0xff, 0xde, 0xad},
    {"navy", 0x00, 0x00, 0x80},
    {"oldlace", 0xfd, 0xf5, 0xe6},
    {"olive", 0x80, 0x80, 0x00},
    {"olivedrab", 0x6b, 0x8e, 0x23},
    {"orange", 0xff, 0xa5, 0x00},
    {"orangered", 0xff, 0x45, 0x00},
    {"orchid", 0xda, 0x70, 0xd6},
    {"palegoldenrod", 0xee, 0xe8, 0xaa},
    {"palegreen", 0x98, 0xfb, 0x98},
    {"paleturquoise", 0xaf, 0xee, 0xee},
    {"palevioletred", 0xdb, 0x70, 0x93},
    {"papayawhip", 0xff, 0xef, 0xd5},
    {"peachpuff", 0xff, 0xda, 0xb9},
    {"peru", 0xcd, 0x85, 0x3f},
    {"pink", 0xff, 0xc0, 0xcb},
    {"plum", 0xdd, 0xa0, 0xdd},
    {"powderblue", 0xb0, 0xe0, 0xe6},
    {"purple", 0x80, 0x00, 0x80},
    {"red", 0xff, 0x00, 0x00},
    {"rosybrown", 0xbc, 0x8f, 0x8f},
    {"royalblue", 0x41, 0x69, 0xe1},
    {"saddlebrown", 0x8b, 0x45, 0x13},
    {"salmon", 0xfa, 0x80, 0x72},
    {"sandybrown", 0xf4, 0xa4, 0x60},
    {"seagreen", 0x2e, 0x8b, 0x57},
    {"seashell", 0xff, 0xf5, 0xee},
    {"sienna", 0xa0, 0x52, 0x2d},
    {"silver", 0xc0, 0xc0, 0xc0},
    {"skyblue", 0x87, 0xce, 0xeb},
    {"slateblue", 0x6a, 0x5a, 0xcd},
    {"slategray", 0x70, 0x80, 0x90},
    {"snow", 0xff, 0xfa, 0xfa},
    {"springgreen", 0x00, 0xff, 0x7f},
    {"steelblue", 0x46, 0x82, 0xb4},
    {"tan", 0xd2, 0xb4, 0x8c},
    {"teal", 0x00, 0x80, 0x80},
    {"thistle", 0xd8, 0xbf, 0xd8},
    {"tomato", 0xff, 0x63, 0x47},
    {"turquoise", 0x40, 0xe0, 0xd0},
    {"violet", 0xee, 0x82, 0xee},
    {"wheat", 0xf5, 0xde, 0xb3},
    {"white", 0xff, 0xff, 0xff},
    {"whitesmoke", 0xf5, 0xf5, 0xf5},
    {"yellow", 0xff, 0xff, 0x00},
    {"yellowgreen", 0x9a, 0xcd, 0x32},
};

bool FindNamedColor(const std::string& name, SkColor* result) {
  const auto it = std::lower_bound(
      std::begin(kNamedColors), std::end(kNamedColors), name.c_str(),
      [](const NamedColor& entry, const char* key) {
        return std::strcmp(entry.name, key) < 0;
      });
  if (it == std::end(kNamedColors) ||
      std::strcmp(it->name, name.c_str()) != 0) {
    return false;
  }
  if (result) {
    *result = SkColorSetRGB(it->r, it->g, it->b);
  }
  return true;
}

bool ParseHslColorString(const std::string& color_string, SkColor* result) {
  // http://www.w3.org/wiki/CSS/Properties/color/HSL#The_format_of_the_HSL_Value
  // The CSS3 specification defines the format of a HSL color as
  // hsl(<number>, <percent>, <percent>)
  // and with alpha, the format is
  // hsla(<number>, <percent>, <percent>, <number>)
  // e.g.: hsl(120, 100%, 50%), hsla(120, 100%, 50%, 0.5);
  double hue = 0.0;
  double saturation = 0.0;
  double lightness = 0.0;
  // 'hsl()' has '1' alpha value implicitly.
  double alpha = 1.0;
  if (!re2::RE2::FullMatch(color_string,
                           "hsl\\((-?[\\d.]+),\\s*([\\d.]+)%,\\s*([\\d.]+)%\\)",
                           &hue, &saturation, &lightness) &&
      !re2::RE2::FullMatch(
          color_string,
          "hsla\\((-?[\\d.]+),\\s*([\\d.]+)%,\\s*([\\d.]+)%,\\s*([\\d.]+)\\)",
          &hue, &saturation, &lightness, &alpha)) {
    return false;
  }

  color_utils::HSL hsl;
  // Normalize the value between 0.0 and 1.0.
  hsl.h = (((static_cast<int>(hue) % 360) + 360) % 360) / 360.0;
  hsl.s = std::clamp(saturation, 0.0, 100.0) / 100.0;
  hsl.l = std::clamp(lightness, 0.0, 100.0) / 100.0;

  SkAlpha sk_alpha = std::clamp(alpha, 0.0, 1.0) * 255;

  *result = color_utils::HSLToSkColor(hsl, sk_alpha);
  return true;
}

}  // anonymous namespace

bool ParseCssColorString(const std::string& color_string, SkColor* result) {
  if (color_string.empty()) {
    return false;
  }
  if (color_string[0] == '#') {
    return ParseHexColorString(color_string, result);
  }
  if (base::StartsWith(color_string, "hsl", base::CompareCase::SENSITIVE)) {
    return ParseHslColorString(color_string, result);
  }
  if (base::StartsWith(color_string, "rgb", base::CompareCase::SENSITIVE)) {
    return ParseRgbColorString(color_string, result);
  }
  if (FindNamedColor(color_string, result)) {
    return true;
  }

  return false;
}

bool ParseHexColorString(const std::string& color_string, SkColor* result) {
  std::string formatted_color;
  // Save a memory allocation -- we never need more than 8 chars.
  formatted_color.reserve(8);

  // Check the string for incorrect formatting.
  if (color_string.empty() || color_string[0] != '#') {
    return false;
  }

  // Convert the string from #FFF format to #FFFFFF format.
  if (color_string.length() == 4 || color_string.length() == 5) {
    for (size_t i = 1; i < color_string.length(); ++i) {
      formatted_color += color_string[i];
      formatted_color += color_string[i];
    }
  } else if (color_string.length() == 7) {
    formatted_color.assign(color_string, 1, 6);
  } else if (color_string.length() == 9) {
    formatted_color.assign(color_string, 1, 8);
  } else {
    return false;
  }

  // Add an alpha if one was not set.
  if (formatted_color.length() == 6) {
    formatted_color += "FF";
  }

  // Convert the hex string to an integer.
  std::array<uint8_t, 4> color_bytes;
  if (!base::HexStringToSpan(formatted_color, color_bytes)) {
    return false;
  }

  *result = SkColorSetARGB(color_bytes[3], color_bytes[0], color_bytes[1],
                           color_bytes[2]);
  return true;
}

bool ParseRgbColorString(const std::string& color_string, SkColor* result) {
  // https://www.w3.org/wiki/CSS/Properties/color/RGB#The_format_of_the_RGB_Value
  // The CSS3 specification defines the format of a RGB color as
  // rgb(<number>, <number>, <number>) or
  // rgb(<percent>, <percent>, <percent>) or
  // and with alpha, the format is
  // rgb(<number>, <number>, <number>, <alphavalue>) or
  // rgba(<percent>, <percent>, <percent>, <alphavalue>)
  // Whitespace is arbitrary.
  // e.g.: rgb(120, 100, 50), rgba(120, 100, 50, 0.5);
  int r = 0;
  int g = 0;
  int b = 0;
  // 'rgb()' has '1' alpha value implicitly.
  double alpha = 1.0;

  // Percentage rgb values are not supported.
  if (base::Contains(color_string, '%')) {
    NOTIMPLEMENTED();
    return false;
  }

  if (!re2::RE2::FullMatch(color_string,
                           "rgb\\(([\\d]+),\\s*([\\d]+),\\s*([\\d]+)\\)", &r,
                           &g, &b) &&
      !re2::RE2::FullMatch(
          color_string,
          "rgba\\(([\\d]+),\\s*([\\d]+),\\s*([\\d]+),\\s*([\\d.]+)\\)", &r, &g,
          &b, &alpha)) {
    return false;
  }

  if (alpha < 0 || alpha > 1.0 || r < 0 || r > 255 || g < 0 || g > 255 ||
      b < 0 || b > 255) {
    return false;
  }

  SkAlpha sk_alpha = alpha * 255;
  *result = SkColorSetARGB(sk_alpha, r, g, b);

  return true;
}

}  // namespace content
