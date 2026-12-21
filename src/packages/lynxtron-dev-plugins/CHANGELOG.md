# @lynx-js/lynxtron-dev-plugins

## 0.0.35

## 0.0.34

## 0.0.33

## 0.0.32

## 0.0.31

## 0.0.30

## 0.0.29

## 0.0.28

## 0.0.27

### Patch Changes

- d11a79d: Keep AutoLink entrypoints from being externalized as ordinary production dependencies so explicit imports and automatic registration share the staged native addon. This prevents duplicate native module instances, including CEF initialization crashes, while preserving externalization for other dependencies.

## 0.0.26

## 0.0.25

## 0.0.24

## 0.0.23

### Patch Changes

- 2a68cb1: Preserve production dependency boundaries in host builds so native npm packages can load their addons. Stop development runtime processes and cancel pending restarts when the compiler or development process closes.

## 0.0.22

### Patch Changes

- e00824d: Register and load the CEF webview through AutoLink. Select literal target-specific
  runtime artifacts from lynx.lib.json, stage them after emit, and resolve generated
  loaders from the application output without copying entire dependency packages.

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

- 005d052: Migrate the Lynxtron shell template host builds from the Rspack CLI to
  Rsbuild, add a first-class Lynxtron Rsbuild plugin, and allow the development
  plugins to run with Rsbuild 2.1.5 and later.
