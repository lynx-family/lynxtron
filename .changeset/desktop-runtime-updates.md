---
'@lynx-js/lynxtron': patch
---

- Restore headless rendering and DevTool screenshots on Linux with Skity and SwiftShader. No X11 or Wayland display is required.
- Enable TestBench replay in the Linux DevTool package so recorded page loads and data updates can be replayed and inspected.
- Fix Linux build and plugin linking errors, and use the fallback video player when building for Linux arm64.
- Backport V8 fixes for WebAssembly compilation and argument bounds checks in wrapped functions.
- Update the bundled Lynx revision from `caddaf4f64d0` to `400684b07210`.
