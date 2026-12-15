---
'@lynx-js/lynxtron': patch
---

- Package production apps with Node debugging disabled by default: `lynxtron-builder` writes the `runAsNode`, `enableNodeOptionsEnvironmentVariable` and `enableNodeCliInspectArguments` fuses to the packaged runtime before signing and verifies them afterwards. DevTool packages keep debugging enabled, and `electronFuses` in the builder config overrides the defaults. Note that `runAsNode: false` breaks `child_process.fork()` with the bundled runtime, and `enableNodeOptionsEnvironmentVariable: false` also disables `NODE_EXTRA_CA_CERTS`.
- Write fuses without downloading the developer runtime when an explicit app or binary target is passed to `lynxtron-fuses`.
