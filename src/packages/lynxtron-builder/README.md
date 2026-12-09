# Lynxtron Builder

`lynxtron-builder` packages applications with the production runtime by default. The installed `lynxtron` CLI uses the DevTool-enabled runtime by default, so the normal development and packaging commands do not require different npm versions.

## Building the npm package

Publish with npm. Both `npm pack` and `npm publish` run `prepack` to install,
patch, and verify the toolchain under `vendor/`. The published package includes
this prepared toolchain, so npm, pnpm, and Yarn consumers do not need an install
script to apply patches. When developing from source, run `npm run prepack` in
this package before invoking the builder.

## Runtime selection

To package a DevTool-enabled application, add this package-specific section to `electron-builder.yml`:

```yaml
lynxtron:
  runtimeVariant: devtool
```

The builder consumes this section before invoking electron-builder. Valid variants are `release` and `devtool`.

You can also override the variant for one command:

```bash
lynxtron-builder --lynxtron-runtime=devtool --mac
```

Selection precedence is command line, `LYNXTRON_RUNTIME_VARIANT`, `electron-builder.yml`, then the `release` default. An explicitly configured `electronDownload` remains authoritative.

## AutoLink native packages

`pluginLynxtron()` stages matching native packages under
`.lynxtron/native`. The builder includes that directory in the final app and
keeps it outside ASAR so native addons and adjacent runtime files remain
loadable.

Every `lynx.lib.json` target must use literal package-relative artifact paths
and standard `os` (`darwin`, `win32`, `linux`) and `arch` (`arm64`, `x64`, `ia32`)
names. Variables, globs, and aliases are rejected. The builder selects the
packaging target from the original staged manifest; it does not expand or
rewrite that manifest.

For macOS targets, Frameworks and nested applications declared by the selected
`platforms.lynxtron.targets` record are copied into `Contents/Frameworks` with
their symbolic links preserved. Nested applications use `appBundles` and are
included before electron-builder signs the outer application. For Windows
targets, declared `files` stay under `app.asar.unpacked`, including the selected
`.node` addon, DLLs, resource packs, and locales.

## Runtime distribution

Default builds fetch the exact Release runtime platform package from the configured npm registry, extract it into the npm cache, and pass the directory to electron-builder as `electronDist`. DevTool builds use the matching DevTool package. Cross-platform targets and macOS universal slices fetch their own target archives independently.

Project/user `.npmrc` registry, scoped registry, authentication and proxy settings apply. Existing explicit `electronDist` or `electronDownload` configuration takes priority. MAS has no published npm runtime and requires an explicit runtime source.

## Production Node fuse policy

Packaging uses Lynxtron's binary Fuses, not a `NODE_ENV` check and not a build
without Node's inspector. The runtime's source defaults stay enabled for
local development. The **packaged copy** gets these defaults after all
`afterPack` hooks and immediately before signing:

| `electronFuses` option | Release | DevTool |
| --- | --- | --- |
| `runAsNode` | `false` | `true` |
| `enableNodeOptionsEnvironmentVariable` | `false` | `true` |
| `enableNodeCliInspectArguments` | `false` | `true` |

The selected variant follows the runtime-selection precedence above, including
when using a custom `electronDist` or `electronDownload`. Build-time selection
only determines the bytes written into the output; setting `NODE_ENV` or
`LYNXTRON_RUNTIME_VARIANT` when launching the packaged executable cannot change
its Fuses.

For an explicit production policy in `electron-builder.yml`:

```yaml
lynxtron:
  runtimeVariant: release
electronFuses:
  runAsNode: false
  enableNodeOptionsEnvironmentVariable: false
  enableNodeCliInspectArguments: false
```

These are electron-builder configuration names, but the bundled toolchain uses
`@lynx-js/lynxtron/fuses` to write Lynxtron's own version-1 wire. Do **not** use
`@electron/fuses` directly on a Lynxtron binary: its layout is different.
`enableEmbeddedAsarIntegrityValidation` and `onlyLoadAppFromAsar` are also
accepted when explicitly configured; otherwise those bytes are preserved.
Other Electron-only options and non-boolean values are rejected.

### Compatibility and security boundaries

- `runAsNode: false` ignores `LYNXTRON_RUN_AS_NODE`. This **breaks use of the
  bundled runtime through `child_process.fork()`**, including the macOS helper.
  Migrate to another execution model, or explicitly set `runAsNode: true` as a
  reviewed compatibility exception. In that case the standalone Node path still
  accepts Node CLI inspector flags; `enableNodeCliInspectArguments: false` only
  gates the normal application path, just as in Electron. Keeping Run-as-Node
  enabled therefore does not fully close external Node debugging entry points.
- `enableNodeOptionsEnvironmentVariable: false` disables `NODE_OPTIONS` and
  `NODE_EXTRA_CA_CERTS` in **both** normal application and Run-as-Node startup.
  Apps relying on environment-injected certificates must migrate their trust
  configuration or explicitly accept enabling this Fuse.
- `enableNodeCliInspectArguments: false` ignores the existing Node debug/inspect
  CLI allowlist and disables Node's debug-signal handler in the normal app path.
  It does not strip the inspector module: trusted app code can still call
  `require('node:inspector').open()`. This policy does not change Lynx DevTools,
  renderer debugging, or unrelated ASAR defaults.
- Explicit `true` overrides are supported for compatibility, but weaken the
  Release policy. A DevTool variant is not a hardened production build.
- Fuses are not a defense against someone who can rewrite and re-sign the
  executable. Sign the final application and use the platform's signature
  enforcement. On Windows the builder includes `lynxtron.dll` in its default
  signing selection (unless signing or that extension is explicitly disabled).

### Validation, universal builds, and prepackaged inputs

The builder only patches the output DLL/framework/executable, never the source
runtime or download cache. It detaches hardlinks, rejects symlinks escaping the
output, and reads the final bytes back. Missing, malformed, incompatible, or
inconsistent slice wires abort packaging. Existing `afterPack`/`afterSign` hooks
are preserved; final verification also catches a hook changing the policy.

Both macOS universal slices must agree. The manual universal merge is verified
and re-signed before distributables are generated; skipped signing is an error
for this merged app (an ad-hoc signature is sufficient for local testing).
Ordinary `--prepackaged` / `--pd` inputs are **verification-only**: prepare the
Fuses before signing that input. A mismatch fails instead of silently editing
an already signed application. MAS inputs are verified before MAS signing.

Use a runtime built with the native `nodeCliInspect` and Run-as-Node
`nodeOptions` fixes. Reading back `false` from an older runtime does not prove
that its native startup honors the Fuse. The wire version intentionally stays
unchanged, so byte-level checks cannot identify such old implementations.
