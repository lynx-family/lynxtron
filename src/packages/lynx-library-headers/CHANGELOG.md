# @lynx-js/lynx-library-headers

## 0.0.35

### Patch Changes

- Updated dependencies [e3dae9d]
  - @lynx-js/lynxtron@0.0.35

## 0.0.34

### Patch Changes

- Updated dependencies [5d69b72]
  - @lynx-js/lynxtron@0.0.34

## 0.0.33

### Patch Changes

- Updated dependencies [0d128cc]
  - @lynx-js/lynxtron@0.0.33

## 0.0.32

### Patch Changes

- Updated dependencies [2b0c000]
- Updated dependencies [00af29e]
  - @lynx-js/lynxtron@0.0.32

## 0.0.31

### Patch Changes

- Updated dependencies [23cb6ab]
  - @lynx-js/lynxtron@0.0.31

## 0.0.30

### Patch Changes

- Updated dependencies [cc9e2ad]
  - @lynx-js/lynxtron@0.0.30

## 0.0.29

### Patch Changes

- Updated dependencies [f0daa50]
  - @lynx-js/lynxtron@0.0.29

## 0.0.28

### Patch Changes

- Updated dependencies [f1f140f]
  - @lynx-js/lynxtron@0.0.28

## 0.0.27

### Patch Changes

- @lynx-js/lynxtron@0.0.27

## 0.0.26

### Patch Changes

- Updated dependencies [787aff7]
  - @lynx-js/lynxtron@0.0.26

## 0.0.25

### Patch Changes

- Updated dependencies [c3b4877]
- Updated dependencies [3c0dbe2]
  - @lynx-js/lynxtron@0.0.25

## 0.0.24

### Patch Changes

- @lynx-js/lynxtron@0.0.24

## 0.0.23

### Patch Changes

- Updated dependencies [2a68cb1]
  - @lynx-js/lynxtron@0.0.23

## 0.0.22

### Patch Changes

- Updated dependencies [e00824d]
  - @lynx-js/lynxtron@0.0.22

## 0.0.21

### Patch Changes

- 61aa47b: Fix skity rendering issue with paints_into_platform_view_slice limited to Window
- Updated dependencies [61aa47b]
  - @lynx-js/lynxtron@0.0.21

## 0.0.20

### Patch Changes

- 331ae3f: Fix CEF webview publish build by using yarn instead of npm to resolve workspace:\* protocol.
- Updated dependencies [331ae3f]
  - @lynx-js/lynxtron@0.0.20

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

- Updated dependencies [d23dd56]
  - @lynx-js/lynxtron@0.0.19
