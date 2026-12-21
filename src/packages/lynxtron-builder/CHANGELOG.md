# @lynx-js/lynxtron-builder

## 0.0.35

## 0.0.34

## 0.0.33

## 0.0.32

### Patch Changes

- 2b0c000: Honor `LYNXTRON_NPM_REGISTRY` when preparing the bundled packaging tools so the builder package can be prepared in environments that cannot reach the default npm registry.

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

## 0.0.28

## 0.0.27

## 0.0.26

## 0.0.25

## 0.0.24

## 0.0.23

## 0.0.22

### Patch Changes

- e00824d: Package staged AutoLink native libraries without application-specific native
  layout configuration. Place declared macOS Frameworks and helper app bundles
  in Contents/Frameworks and keep native runtime files outside ASAR. Remove the
  template's duplicate application copy and load its Lynx bundle relative to the
  packaged main entry.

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
