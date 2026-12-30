// Copyright 2012 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "skia/ext/skia_utils_mac.h"

#import <AppKit/AppKit.h>
#include <stdint.h>

#include <memory>

#include "base/apple/scoped_cftyperef.h"
#include "base/check.h"

namespace {

CGBitmapInfo ComputeCGBitmapInfo(SkColorType color_type,
                                 SkAlphaType alpha_type) {
  if (color_type == kBGRA_8888_SkColorType) {
    CGBitmapInfo info = kCGBitmapByteOrder32Little;
    switch (alpha_type) {
      case kOpaque_SkAlphaType:
        return info | kCGImageAlphaNoneSkipFirst;
      case kPremul_SkAlphaType:
        return info | kCGImageAlphaPremultipliedFirst;
      case kUnpremul_SkAlphaType:
        return info | kCGImageAlphaFirst;
      default:
        return info;
    }
  }
  CGBitmapInfo info = kCGBitmapByteOrder32Big;
  switch (alpha_type) {
    case kOpaque_SkAlphaType:
      return info | kCGImageAlphaNoneSkipLast;
    case kPremul_SkAlphaType:
      return info | kCGImageAlphaPremultipliedLast;
    case kUnpremul_SkAlphaType:
      return info | kCGImageAlphaLast;
    default:
      return info;
  }
}

CGImageRef CreateCGImageRefWithColorSpace(const SkBitmap& bm,
                                          CGColorSpaceRef color_space) {
  if (bm.drawsNothing()) {
    return nullptr;
  }
  if (bm.colorType() != kRGBA_8888_SkColorType &&
      bm.colorType() != kBGRA_8888_SkColorType) {
    return nullptr;
  }

  auto owned_bitmap = std::make_unique<SkBitmap>(bm);
  const size_t byte_size = owned_bitmap->computeByteSize();
  void* pixels = owned_bitmap->getPixels();
  const int width = owned_bitmap->width();
  const int height = owned_bitmap->height();
  const size_t row_bytes = owned_bitmap->rowBytes();
  const CGBitmapInfo bitmap_info =
      ComputeCGBitmapInfo(owned_bitmap->colorType(), owned_bitmap->alphaType());

  base::apple::ScopedCFTypeRef<CGDataProviderRef> data_provider(
      CGDataProviderCreateWithData(owned_bitmap.get(), pixels, byte_size,
                                   [](void* p, const void*, size_t) {
                                     delete reinterpret_cast<SkBitmap*>(p);
                                   }));
  if (!data_provider) {
    return nullptr;
  }
  owned_bitmap.release();

  base::apple::ScopedCFTypeRef<CGColorSpaceRef> owned_cs;
  if (!color_space) {
    owned_cs.reset(CGColorSpaceCreateDeviceRGB());
    color_space = owned_cs.get();
  }

  return CGImageCreate(width, height, 8, 32, row_bytes, color_space,
                       bitmap_info, data_provider.get(), nullptr, false,
                       kCGRenderingIntentDefault);
}

}  // namespace

namespace skia {

NSColor* SkColorToSRGBNSColor(SkColor color) {
  const CGFloat components[] = {
      SkColorGetR(color) / 255.0f, SkColorGetG(color) / 255.0f,
      SkColorGetB(color) / 255.0f, SkColorGetA(color) / 255.0f};
  return [NSColor colorWithColorSpace:[NSColorSpace sRGBColorSpace]
                           components:components
                                count:4];
}

SkBitmap NSImageRepToSkBitmapWithColorSpace(NSImageRep* image_rep,
                                            NSSize size,
                                            bool is_opaque,
                                            CGColorSpaceRef color_space) {
  DCHECK(image_rep != nullptr);

  SkBitmap bitmap;
  if (!bitmap.tryAllocN32Pixels(size.width, size.height, is_opaque)) {
    return bitmap;
  }

  void* data = bitmap.getPixels();

#define HAS_RGBA_SHIFTS(r, g, b, a)                                     \
  (SK_R32_SHIFT == (r) && SK_G32_SHIFT == (g) && SK_B32_SHIFT == (b) && \
   SK_A32_SHIFT == (a))
#if defined(SK_CPU_LENDIAN) && HAS_RGBA_SHIFTS(0, 8, 16, 24)
  base::apple::ScopedCFTypeRef<CGContextRef> context(CGBitmapContextCreate(
      data, size.width, size.height, 8, size.width * 4, color_space,
      uint32_t{kCGImageAlphaPremultipliedLast} | kCGBitmapByteOrder32Big));
#else
#error Match Skia's image memory layout.
#endif
#undef HAS_RGBA_SHIFTS

  DCHECK(context);

  [NSGraphicsContext saveGraphicsState];

  NSGraphicsContext* context_cocoa =
      [NSGraphicsContext graphicsContextWithCGContext:context.get() flipped:NO];
  [NSGraphicsContext setCurrentContext:context_cocoa];

  NSRect drawRect = NSMakeRect(0, 0, size.width, size.height);
  [image_rep drawInRect:drawRect
               fromRect:NSZeroRect
              operation:NSCompositingOperationCopy
               fraction:1.0
         respectFlipped:NO
                  hints:nil];

  [NSGraphicsContext restoreGraphicsState];

  return bitmap;
}

NSBitmapImageRep* SkBitmapToNSBitmapImageRepWithColorSpace(
    const SkBitmap& skiaBitmap,
    CGColorSpaceRef colorSpace) {
  base::apple::ScopedCFTypeRef<CGImageRef> cgimage(
      CreateCGImageRefWithColorSpace(skiaBitmap, colorSpace));
  if (!cgimage) {
    return nil;
  }

  return [[NSBitmapImageRep alloc] initWithCGImage:cgimage.get()];
}

NSImage* SkBitmapToNSImage(const SkBitmap& skiaBitmap) {
  if (skiaBitmap.isNull()) {
    return nil;
  }

  NSBitmapImageRep* imageRep =
      SkBitmapToNSBitmapImageRepWithColorSpace(skiaBitmap, nullptr);
  if (!imageRep) {
    return nil;
  }

  NSImage* image = [[NSImage alloc] init];
  [image addRepresentation:imageRep];
  image.size = NSMakeSize(skiaBitmap.width(), skiaBitmap.height());
  return image;
}

}  // namespace skia
