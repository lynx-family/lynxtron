# @lynx-js/lynxtron

## 0.0.35

### Patch Changes

- e3dae9d: - Load font tables on demand through the Textra C API integration instead of copying full system font files into memory during HarfBuzz shaping.
  - Build Windows standard and DevTool runtime ZIPs with GN `lynxtron_dist_zip` and clean up default app launcher startup.
  - Update the bundled Lynx revision from `400684b07210` to `68a42673034e` and `lynx-textra` from `23b675470cf0` to `24b80df86aac`.

## 0.0.34

### Patch Changes

- 5d69b72: - Package production apps with Node debugging disabled by default: `lynxtron-builder` writes the `runAsNode`, `enableNodeOptionsEnvironmentVariable` and `enableNodeCliInspectArguments` fuses to the packaged runtime before signing and verifies them afterwards. DevTool packages keep debugging enabled, and `electronFuses` in the builder config overrides the defaults. Note that `runAsNode: false` breaks `child_process.fork()` with the bundled runtime, and `enableNodeOptionsEnvironmentVariable: false` also disables `NODE_EXTRA_CA_CERTS`.
  - Write fuses without downloading the developer runtime when an explicit app or binary target is passed to `lynxtron-fuses`.

## 0.0.33

### Patch Changes

- 0d128cc: - Restore headless rendering and DevTool screenshots on Linux with Skity and SwiftShader. No X11 or Wayland display is required.
  - Enable TestBench replay in the Linux DevTool package so recorded page loads and data updates can be replayed and inspected.
  - Fix Linux build and plugin linking errors, and use the fallback video player when building for Linux arm64.
  - Backport V8 fixes for WebAssembly compilation and argument bounds checks in wrapped functions.
  - Update the bundled Lynx revision from `caddaf4f64d0` to `400684b07210`.

## 0.0.32

### Patch Changes

- 2b0c000: - Fix a macOS crash when `LynxWindow.destroy()` is called during a fullscreen transition. Ordinary close requests can still be canceled and, if allowed, wait for the transition to finish.
  - Fix a crash during shutdown when a native Node-API thread-safe function is still pending, and start tearing down the Lynx runtime when its native window closes.
  - Route local templates through protocol handlers while preserving file and ASAR fallback and handling relative and percent-escaped paths.
  - Forward the `LynxWindow` `softwareRendering` option to the Lynx view.
  - Fix Lynx service registration order and pass through event reporter configuration.
  - Restore the full ICU data bundle for desktop runtimes.
  - Update bundled Node.js TLS trust by removing distrusted root certificates and blocking distrusted public keys.
  - Fix helper process startup in Mac App Store builds.
  - Capture Windows fail-fast crashes through Windows Error Reporting.
  - Let non-root users run globally installed runtimes on macOS and Linux after installation with elevated privileges.
  - Fix release ZIP creation when files or directories have timestamps before 1980.
- 00af29e: Include the requesting LynxWindow.id in protocol handler and request rewriter callbacks.

## 0.0.31

### Patch Changes

- 23cb6ab: Support pnpm installation and application packaging. Fix resource paths in the
  generated template's `dev:web` command. Restore requestAnimationFrame callbacks
  on macOS. Enter the owning V8 context before TSFN callbacks and finalizers,
  preventing native preload Promise and callback operations from aborting.

## 0.0.30

### Patch Changes

- cc9e2ad: Distribute desktop runtimes through platform-specific npm packages so installation and application packaging can use configured npm mirrors instead of GitHub release downloads.

## 0.0.29

### Patch Changes

- f0daa50: Align Web Host declarations with the existing implementation: use `nodejs.scriptURL` for background adapter scripts and accept multiple arguments in main-thread bridge handlers. This fixes type errors in the generated Web template without changing runtime behavior.

## 0.0.28

### Patch Changes

- f1f140f: Enter the owning V8 context before Node-API async work completion callbacks, preventing preload native async operations from aborting when multiple Node environments share an isolate.

## 0.0.27

## 0.0.26

### Patch Changes

- 787aff7: Let Windows choose the GPU in public runtime and CEF helper releases by default. Add a publish workflow option to request high-performance graphics while preserving the existing preference in source builds.

## 0.0.25

### Patch Changes

- c3b4877: Upgrade Lynx to give macOS surfaces unique texture lifetime IDs, preventing stale partial-repaint damage from leaving unpainted margins when Metal texture addresses are reused.
- 3c0dbe2: Start asynchronous Windows graphics prewarming before ICU and Node/V8 initialization to overlap D3D11 device preparation with application startup.

## 0.0.24

## 0.0.23

### Patch Changes

- 2a68cb1: Update Lynx to include CEF application profile isolation on Windows and macOS and the macOS WebView message bridge fix. Windows uses the host AppUserModelID, with an executable-name fallback. Document identity setup and report profile conflicts without incorrectly rejecting concurrent applications with distinct identities.

## 0.0.22

### Patch Changes

- e00824d: Build Windows CEF against the source-built Lynxtron import library and stage the
  addon, subprocess, and runtime resources through the package build command.
  Restore macOS Framework links omitted by npm packaging and adopt the upstream
  CEF fixes. Source builds can skip downloading an unpublished Lynxtron runtime.

## 0.0.21

### Patch Changes

- 61aa47b: Fix skity rendering issue with paints_into_platform_view_slice limited to Window

## 0.0.20

### Patch Changes

- 331ae3f: Fix CEF webview publish build by using yarn instead of npm to resolve workspace:\* protocol.

## 0.0.19

### Patch Changes

- d23dd56: Declare support for Node.js 24 and 26 across all published Lynxtron packages
  while retaining Node.js 22.18 and later within the Node.js 22 release line.
  Use the maintained zip-lib extraction APIs, backed by yauzl 3, so binary
  installation completes safely on Node.js 26. Serialize concurrent runtime
  installation across processes so simultaneous first launches reuse one download.

  Publish Release and DevTool runtimes under one package version. The `lynxtron`
  CLI defaults to DevTool while `lynxtron-builder` defaults to Release, with CLI,
  environment, and electron-builder.yml overrides for explicit selection.
  Keep Release and DevTool downloads under distinct electron-builder cache keys so
  switching variants at the same version cannot reuse the other runtime archive.
  Publish both macOS x64 and arm64 runtime archives so universal packaging can
  resolve both slices for Release and DevTool builds.
