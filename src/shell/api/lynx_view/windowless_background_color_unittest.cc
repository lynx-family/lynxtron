// Copyright 2026 The Lynxtron Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/include/closure.h"
#include "base/include/fml/message_loop.h"
#include "clay/common/graphics/screenshot.h"
#include "clay/common/trail_settings.h"
#include "clay/flow/layers/container_layer.h"
#include "clay/flow/layers/drawable_image_layer.h"
#include "clay/flow/layers/layer_tree.h"
#include "clay/gfx/style/color.h"
#include "clay/shell/common/display_compositor.h"
#include "clay/shell/common/rasterizer.h"
#include "clay/shell/common/services/platform_const_service.h"
#include "clay/shell/common/services/raster_frame_service.h"
#include "clay/shell/common/services/screenshot_encoder.h"
#include "clay/shell/common/shared_image_surface.h"
#include "lynx/platform/embedder/public/lynx_windowless_renderer.h"
#include "shell/api/lynx_view/windowless_renderer.h"
#include "shell/ui/gfx/codec/png_codec.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkData.h"
#include "third_party/skia/include/core/SkImage.h"
#include "third_party/skia/include/core/SkImageInfo.h"
#include "third_party/skia/include/core/SkPixmap.h"
#include "third_party/skia/include/core/SkSamplingOptions.h"
#include "third_party/skia/include/core/SkStream.h"
#include "third_party/skia/include/core/SkSurface.h"
#include "third_party/skia/include/encode/SkPngEncoder.h"

namespace lynxtron {
namespace {

class TestDisplaySurface : public clay::Surface {
 public:
  bool IsValid() override { return true; }
  bool AllowsDrawingWhenGpuDisabled() const override { return true; }
  clay::GrContext* GetContext() override { return nullptr; }
  clay::GrContextPtr GetContextPtr() override { return nullptr; }
  skity::Matrix GetRootTransformation() const override { return {}; }
  std::unique_ptr<clay::SurfaceFrame> AcquireFrame(
      const skity::Vec2&) override {
    return nullptr;
  }
  std::unique_ptr<clay::GLContextResult> MakeRenderContextCurrent() override {
    return std::make_unique<clay::GLContextDefaultResult>(true);
  }
};

class TestPresentSurface final : public TestDisplaySurface {
 public:
  TestPresentSurface()
      : output(this, 1, true, clay::SharedImageSurface::Storage::kSnapshot) {}

  std::unique_ptr<clay::SurfaceFrame> AcquireFrame(
      const skity::Vec2& size) override {
    std::shared_ptr<clay::SurfaceFrame> frame = output.AcquireFrame(size);
    if (!frame) {
      return nullptr;
    }
    return std::make_unique<clay::SurfaceFrame>(
        frame->GetSurface(), frame->framebuffer_info(),
        [frame](clay::SurfaceFrame&, clay::GrCanvas*) {
          return frame->Submit();
        },
        [this](const clay::SurfaceFrame::SubmitInfo&) {
          ++submitted;
          return true;
        },
        size);
  }

  clay::SharedImageSurface output;
  int submitted = 0;
};

class SolidDisplayLayer final : public clay::Layer {
 public:
  SolidDisplayLayer(skity::Rect bounds, clay::Color color)
      : bounds_(bounds), color_(color) {}

  bool SupportsDisplayScene() const override { return true; }

  void Preroll(clay::PrerollContext*) override { set_paint_bounds(bounds_); }

  void Paint(clay::PaintContext& context) const override {
    ++paints;
    clay::GrPaint paint;
    PAINT_SET_COLOR(paint, clay::ToSk(color_));
    CANVAS_DRAW_RECT(context.canvas, bounds_, paint);
  }

  mutable int paints = 0;

 private:
  skity::Rect bounds_;
  clay::Color color_;
};

class SolidDrawableImage final : public clay::DrawableImage {
 public:
  ImageType GetType() const override { return ImageType::kMock; }
  void SetFrameAvailableCallback(const fml::closure&) override {}
  void MarkNewFrameAvailable() override {}
  void OnDrawableImageUnregistered() override {}
  void OnGrContextCreated() override {}
  void OnGrContextDestroyed() override {}

  void Paint(PaintContext& context,
             const skity::Rect& bounds,
             bool,
             const clay::GrSamplingOptions&,
             FitMode) override {
    ++paints;
    clay::GrPaint paint =
        context.sk_paint ? *context.sk_paint : clay::GrPaint();
#ifndef ENABLE_SKITY
    const float alpha = paint.getAlphaf();
#else
    const float alpha = paint.GetAlphaF();
#endif
    PAINT_SET_COLOR(paint, clay::ToSk(color));
    PAINT_SET_ALPHAF(paint, alpha);
    CANVAS_DRAW_RECT(context.canvas, bounds, paint);
  }

  clay::Color color = clay::Color::kRed();
  int paints = 0;
};

class DisplayCompositorTrail final
    : public lynx::service::trail_service::LynxTrailService {
 public:
  bool enabled = false;

 private:
  std::optional<std::string> get_value_impl(
      const lynx::service::trail_service::SettingKeyBase& key) override {
    if (&key == &clay::setting::CLAY_ENABLE_DISPLAY_COMPOSITOR && enabled) {
      return "true";
    }
    return std::nullopt;
  }
};

DisplayCompositorTrail* RegisterDisplayCompositorTrail() {
  using lynx::service::trail_service::LynxTrailService;
  static auto* trail = new DisplayCompositorTrail;
  lynx::service::register_service<LynxTrailService>([] { return trail; });
  return trail;
}

std::unique_ptr<clay::FrameTimingsRecorder> StartFrameTimings() {
  auto recorder = std::make_unique<clay::FrameTimingsRecorder>();
  const auto now = lynx::fml::TimePoint::Now();
  recorder->RecordVsync(now, now);
  recorder->RecordBuildStart(now);
  recorder->RecordBuildEnd(now);
  return recorder;
}

struct RgbaPixel {
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;
  uint8_t a = 0;
};

// Reads premultiplied RGBA channels from the presented CPU snapshot image.
RgbaPixel ReadPresentedPremulPixel(TestPresentSurface& surface, int x, int y) {
  auto displayed = surface.output.image();
  EXPECT_TRUE(displayed);
  if (!displayed) {
    return {};
  }
#ifndef ENABLE_SKITY
  auto raster_image = displayed->makeRasterImage();
  EXPECT_TRUE(raster_image);
  SkPixmap pixmap;
  EXPECT_TRUE(raster_image && raster_image->peekPixels(&pixmap));
  const auto info =
      SkImageInfo::Make(1, 1, kRGBA_8888_SkColorType, kPremul_SkAlphaType);
  uint8_t rgba[4] = {};
  EXPECT_TRUE(pixmap.readPixels(info, rgba, 4, x, y));
  return {rgba[0], rgba[1], rgba[2], rgba[3]};
#else
  const auto* pixmap = displayed->GetPixmap();
  EXPECT_TRUE(pixmap && *pixmap);
  if (!pixmap || !*pixmap) {
    return {};
  }
  const uint8_t* px = (*pixmap)->Addr8(x, y);
  return {px[0], px[1], px[2], px[3]};
#endif
}

void ExpectRgbaNear(const RgbaPixel& actual,
                    uint8_t r,
                    uint8_t g,
                    uint8_t b,
                    uint8_t a,
                    int tolerance = 1) {
  EXPECT_NEAR(actual.r, r, tolerance);
  EXPECT_NEAR(actual.g, g, tolerance);
  EXPECT_NEAR(actual.b, b, tolerance);
  EXPECT_NEAR(actual.a, a, tolerance);
}

bool DecodeEncodedPngScreenshot(const clay::ScreenshotEncodeResult& encoded,
                                std::vector<unsigned char>* rgba,
                                int* width,
                                int* height) {
  if (!encoded.data) {
    return false;
  }
  const std::string_view b64(
      static_cast<const char*>(DATA_GET_DATA(encoded.data)),
      DATA_GET_SIZE(encoded.data));
  std::string png_bytes;
  if (!base::Base64Decode(b64, &png_bytes)) {
    return false;
  }
  return gfx::PNGCodec::Decode(
      reinterpret_cast<const unsigned char*>(png_bytes.data()),
      png_bytes.size(), gfx::PNGCodec::FORMAT_RGBA, rgba, width, height);
}

RgbaPixel ReadDecodedPngPixel(const std::vector<unsigned char>& rgba,
                              int width,
                              int x,
                              int y) {
  const size_t offset =
      (static_cast<size_t>(y) * static_cast<size_t>(width) + x) * 4;
  return {rgba[offset], rgba[offset + 1], rgba[offset + 2], rgba[offset + 3]};
}

TEST(WindowlessBackgroundColorTest,
     DisplaySceneClearsToHostBackdropAndRetainedRepaint) {
  auto* trail = RegisterDisplayCompositorTrail();
  fml::ScopedCleanupClosure reset_trail([trail] { trail->enabled = false; });
  trail->enabled = true;

  lynx::fml::MessageLoop::EnsureInitializedForCurrentThread();
  auto runner = lynx::fml::MessageLoop::GetCurrent().GetTaskRunner();
  auto manager = clay::ServiceManager::Create({runner, runner, runner, runner});
  clay::Settings settings;
  settings.enable_sync_compositor = true;
  settings.enable_host_driven_windowless_draw = true;
  manager->RegisterService<clay::PlatformConstService>(
      std::make_shared<clay::PlatformConstService>(settings, true, nullptr));

  clay::Rasterizer rasterizer(manager);
  manager->Attach<clay::Owner::kRaster>(
      clay::RasterServiceContext{.rasterizer = &rasterizer});
  fml::ScopedCleanupClosure detach_raster(
      [&] { manager->Detach<clay::Owner::kRaster>(); });

  // Configure host backdrop before surface setup so Rasterizer::Setup forwards
  // the initial color into DisplayCompositor.
  rasterizer.SetBackgroundColor(0xFF112233u);
  auto output = std::make_unique<TestPresentSurface>();
  auto* observed = output.get();
  rasterizer.Setup(std::move(output));
  ASSERT_TRUE(rasterizer.UsesDisplayCompositor());

  clay::Puppet<clay::Owner::kRaster, clay::RasterFrameService> frame_service =
      manager->GetService<clay::RasterFrameService>();
  frame_service->SetOutputSurfaceValid(true);
  frame_service->SetMeaningfulLayout(true);

  auto image = std::make_shared<SolidDrawableImage>();
  rasterizer.GetDrawableImageRegistry()->RegisterDrawableImage(image);

  // Static layer covers x=[0,4), DrawableImageLayer covers [4,10)x[3,9),
  // leaving x=[10,16) uncovered so the host backdrop must show through.
  auto static_panel = std::make_shared<SolidDisplayLayer>(
      skity::Rect::MakeXYWH(0, 0, 4, 12), clay::Color(0xFF0000FFu));
  auto root = std::make_shared<clay::ContainerLayer>();
  root->Add(static_panel);
  root->Add(std::make_shared<clay::DrawableImageLayer>(
      skity::Vec2(4, 3), skity::Vec2(6, 6), image->Id(), false,
      clay::ImageSampling::kNearestNeighbor));
  auto tree = std::make_shared<clay::LayerTree>(skity::Vec2(16, 12), 1.0f);
  tree->set_root_layer(root);

  frame_service->ForceCommit(tree, StartFrameTimings());
  ASSERT_EQ(observed->submitted, 1);
  ASSERT_TRUE(rasterizer.CanPresentImage(image->Id()));
  EXPECT_EQ(static_panel->paints, 1);

  ExpectRgbaNear(ReadPresentedPremulPixel(*observed, 2, 6), 0x00, 0x00, 0xFF,
                 0xFF, 0);
  ExpectRgbaNear(ReadPresentedPremulPixel(*observed, 6, 5), 0xFF, 0x00, 0x00,
                 0xFF, 0);
  ExpectRgbaNear(ReadPresentedPremulPixel(*observed, 13, 6), 0x11, 0x22, 0x33,
                 0xFF, 0);

  // Retained DisplayScene re-present after runtime SetBackgroundColor must
  // clear uncovered output pixels to the updated backdrop without re-painting
  // static DisplayScene slices.
  image->color = clay::Color(0xFFFFFF00u);
  rasterizer.SetBackgroundColor(0xFF00AA55u);
  ASSERT_TRUE(rasterizer.DrawDisplay(lynx::fml::TimePoint::Now()));
  EXPECT_EQ(observed->submitted, 2);
  EXPECT_EQ(static_panel->paints, 1);
  ExpectRgbaNear(ReadPresentedPremulPixel(*observed, 6, 5), 0xFF, 0xFF, 0x00,
                 0xFF, 0);
  ExpectRgbaNear(ReadPresentedPremulPixel(*observed, 13, 6), 0x00, 0xAA, 0x55,
                 0xFF, 0);

  // Semi-transparent host backdrop via RequestDisplayFrame + DemandDrawHw.
  rasterizer.SetBackgroundColor(0x80FF0000u);
  frame_service->RequestDisplayFrame(image->Id());
  EXPECT_TRUE(frame_service->DemandDrawHw());
  EXPECT_EQ(observed->submitted, 3);
  ExpectRgbaNear(ReadPresentedPremulPixel(*observed, 13, 6), 128, 0, 0, 128);

  // Non-DisplayScene composition (no DrawableImageLayer, scene_ == nullptr)
  // must not double-composite a semi-transparent host backdrop.
  auto plain_tree =
      std::make_shared<clay::LayerTree>(skity::Vec2(16, 12), 1.0f);
  plain_tree->set_root_layer(std::make_shared<clay::ContainerLayer>());
  ASSERT_EQ(rasterizer.Draw(plain_tree, StartFrameTimings()),
            clay::RasterStatus::kSuccess);
  ASSERT_EQ(rasterizer.Draw(plain_tree, StartFrameTimings()),
            clay::RasterStatus::kSuccess);
  ExpectRgbaNear(ReadPresentedPremulPixel(*observed, 13, 6), 128, 0, 0, 128);

  // CleanForRecycle resets both Rasterizer and DisplayCompositor backdrops.
  rasterizer.CleanForRecycle();
  rasterizer.GetDrawableImageRegistry()->RegisterDrawableImage(image);
  ASSERT_EQ(rasterizer.Draw(tree, StartFrameTimings()),
            clay::RasterStatus::kSuccess);
  ExpectRgbaNear(ReadPresentedPremulPixel(*observed, 13, 6), 0, 0, 0, 0, 0);

  rasterizer.Teardown();
}

TEST(WindowlessBackgroundColorTest,
     TranslucentScreenshotEncodesUnpremultipliedPngRgb) {
  lynx::fml::MessageLoop::EnsureInitializedForCurrentThread();
  auto runner = lynx::fml::MessageLoop::GetCurrent().GetTaskRunner();
  auto manager = clay::ServiceManager::Create({runner, runner, runner, runner});
  clay::Settings settings;
  manager->RegisterService<clay::PlatformConstService>(
      std::make_shared<clay::PlatformConstService>(settings, true, nullptr));

  clay::Rasterizer rasterizer(manager);
  manager->Attach<clay::Owner::kRaster>(
      clay::RasterServiceContext{.rasterizer = &rasterizer});
  fml::ScopedCleanupClosure detach_raster(
      [&] { manager->Detach<clay::Owner::kRaster>(); });

  rasterizer.Setup(std::make_unique<TestPresentSurface>());

  auto root = std::make_shared<clay::ContainerLayer>();
  root->Add(std::make_shared<SolidDisplayLayer>(
      skity::Rect::MakeXYWH(0, 0, 4, 4), clay::Color(0xFF00FF00u)));
  auto tree = std::make_shared<clay::LayerTree>(skity::Vec2(8, 8), 1.0f);
  tree->set_root_layer(root);

  // Semi-transparent red host backdrop 0x80FF0000: premultiplied snapshot
  // storage holds (128, 0, 0, 128), while PNG output must encode straight
  // unpremultiplied RGBA (255, 0, 0, 128) at both native and scaled sizes.
  rasterizer.SetBackgroundColor(0x80FF0000u);
  ASSERT_EQ(rasterizer.Draw(tree, StartFrameTimings()),
            clay::RasterStatus::kSuccess);

  auto raw_snapshot = rasterizer.ScreenshotLastLayerTree(
      clay::ScreenshotData::ScreenshotType::UncompressedImage,
      /*base64_encode=*/false, std::nullopt);
  ASSERT_TRUE(raw_snapshot.data);
  ASSERT_EQ(raw_snapshot.frame_size, skity::Vec2(8, 8));

  clay::ScreenshotRequest unscaled_request;
  unscaled_request.type_ = clay::ScreenshotType::PNG;
  unscaled_request.page_width_ = 8;
  unscaled_request.page_height_ = 8;
  std::vector<unsigned char> rgba_1x;
  int w_1x = 0;
  int h_1x = 0;
  ASSERT_TRUE(DecodeEncodedPngScreenshot(
      clay::ScreenshotEncoder::ScaleAndEncode(raw_snapshot, unscaled_request),
      &rgba_1x, &w_1x, &h_1x));
  ASSERT_EQ(w_1x, 8);
  ASSERT_EQ(h_1x, 8);
  ExpectRgbaNear(ReadDecodedPngPixel(rgba_1x, w_1x, 1, 1), 0, 255, 0, 255, 0);
  ExpectRgbaNear(ReadDecodedPngPixel(rgba_1x, w_1x, 6, 6), 255, 0, 0, 128);

  clay::ScreenshotRequest scaled_request = unscaled_request;
  scaled_request.max_width_ = 4;
  scaled_request.max_height_ = 4;
  std::vector<unsigned char> rgba_half;
  int w_half = 0;
  int h_half = 0;
  ASSERT_TRUE(DecodeEncodedPngScreenshot(
      clay::ScreenshotEncoder::ScaleAndEncode(raw_snapshot, scaled_request),
      &rgba_half, &w_half, &h_half));
  ASSERT_EQ(w_half, 4);
  ASSERT_EQ(h_half, 4);
  ExpectRgbaNear(ReadDecodedPngPixel(rgba_half, w_half, 0, 0), 0, 255, 0, 255);
  ExpectRgbaNear(ReadDecodedPngPixel(rgba_half, w_half, 3, 3), 255, 0, 0, 128);

  // Opaque control backdrop (#123456).
  rasterizer.SetBackgroundColor(0xFF123456u);
  ASSERT_EQ(rasterizer.Draw(tree, StartFrameTimings()),
            clay::RasterStatus::kSuccess);
  auto opaque_snapshot = rasterizer.ScreenshotLastLayerTree(
      clay::ScreenshotData::ScreenshotType::UncompressedImage,
      /*base64_encode=*/false, std::nullopt);
  std::vector<unsigned char> rgba_opaque;
  int w_op = 0;
  int h_op = 0;
  ASSERT_TRUE(
      DecodeEncodedPngScreenshot(clay::ScreenshotEncoder::ScaleAndEncode(
                                     opaque_snapshot, unscaled_request),
                                 &rgba_opaque, &w_op, &h_op));
  ExpectRgbaNear(ReadDecodedPngPixel(rgba_opaque, w_op, 6, 6), 0x12, 0x34, 0x56,
                 0xFF, 0);

  rasterizer.Teardown();
}

TEST(WindowlessBackgroundColorTest,
     SkiaPremulSnapshotEncodesUnpremultipliedPngRgb) {
  // Reproduce OffscreenSurface (!opaque) -> premul RGBA8888 raw snapshot bytes
  // -> SkImages::RasterFromData(kPremul_SkAlphaType) -> SkPngEncoder::Encode.
  const auto surface_info =
      SkImageInfo::Make(8, 8, kRGBA_8888_SkColorType, kPremul_SkAlphaType);
  sk_sp<SkSurface> offscreen = SkSurface::MakeRaster(surface_info);
  ASSERT_TRUE(offscreen);
  offscreen->getCanvas()->clear(0x80FF0000u);
  SkPaint green_paint;
  green_paint.setColor(0xFF00FF00u);
  offscreen->getCanvas()->drawRect(SkRect::MakeXYWH(0, 0, 4, 4), green_paint);

  sk_sp<SkImage> cpu_snapshot = offscreen->makeImageSnapshot();
  ASSERT_TRUE(cpu_snapshot);
  SkPixmap snapshot_pixmap;
  ASSERT_TRUE(cpu_snapshot->peekPixels(&snapshot_pixmap));
  sk_sp<SkData> raw_bytes = SkData::MakeWithCopy(
      snapshot_pixmap.addr32(), snapshot_pixmap.computeByteSize());
  ASSERT_TRUE(raw_bytes);

  auto wrapped = SkImages::RasterFromData(surface_info, raw_bytes, 8 * 4);
  ASSERT_TRUE(wrapped);

  // Unscaled PNG encode.
  SkPixmap unscaled_pixmap;
  ASSERT_TRUE(wrapped->peekPixels(&unscaled_pixmap));
  SkDynamicMemoryWStream png_1x_stream;
  ASSERT_TRUE(SkPngEncoder::Encode(&png_1x_stream, unscaled_pixmap,
                                   SkPngEncoder::Options{}));
  sk_sp<SkData> png_1x = png_1x_stream.detachAsData();
  std::vector<unsigned char> rgba_1x;
  int w_1x = 0;
  int h_1x = 0;
  ASSERT_TRUE(gfx::PNGCodec::Decode(png_1x->bytes(), png_1x->size(),
                                    gfx::PNGCodec::FORMAT_RGBA, &rgba_1x, &w_1x,
                                    &h_1x));
  ExpectRgbaNear(ReadDecodedPngPixel(rgba_1x, w_1x, 1, 1), 0, 255, 0, 255, 0);
  ExpectRgbaNear(ReadDecodedPngPixel(rgba_1x, w_1x, 6, 6), 255, 0, 0, 128);

  // Scaled (0.5x) PNG encode.
  SkBitmap scaled_bitmap;
  ASSERT_TRUE(scaled_bitmap.tryAllocPixels(
      wrapped->imageInfo().makeDimensions(SkISize::Make(4, 4))));
  SkPixmap scaled_pixmap;
  ASSERT_TRUE(scaled_bitmap.peekPixels(&scaled_pixmap));
  ASSERT_TRUE(wrapped->scalePixels(
      scaled_pixmap,
      SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kNone),
      SkImage::kDisallow_CachingHint));
  SkDynamicMemoryWStream png_half_stream;
  ASSERT_TRUE(SkPngEncoder::Encode(&png_half_stream, scaled_pixmap,
                                   SkPngEncoder::Options{}));
  sk_sp<SkData> png_half = png_half_stream.detachAsData();
  std::vector<unsigned char> rgba_half;
  int w_half = 0;
  int h_half = 0;
  ASSERT_TRUE(gfx::PNGCodec::Decode(png_half->bytes(), png_half->size(),
                                    gfx::PNGCodec::FORMAT_RGBA, &rgba_half,
                                    &w_half, &h_half));
  ExpectRgbaNear(ReadDecodedPngPixel(rgba_half, w_half, 0, 0), 0, 255, 0, 255);
  ExpectRgbaNear(ReadDecodedPngPixel(rgba_half, w_half, 3, 3), 255, 0, 0, 128);
}

TEST(WindowlessBackgroundColorTest,
     WindowlessRendererCapiSafeBeforeEngineReady) {
  auto renderer = CreateWindowlessRenderer();
  ASSERT_TRUE(renderer);
  lynx_windowless_renderer_set_background_color(nullptr, 0xFF112233u);
  lynx_windowless_renderer_set_background_color(renderer->Impl(), 0xFF112233u);
}

}  // namespace
}  // namespace lynxtron
