---
'@lynx-js/lynxtron': patch
---

- Fix a macOS crash when `LynxWindow.destroy()` is called during a fullscreen transition. Ordinary close requests can still be canceled and, if allowed, wait for the transition to finish.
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
