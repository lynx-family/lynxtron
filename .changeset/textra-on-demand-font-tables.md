---
'@lynx-js/lynxtron': patch
---

- Load font tables on demand through the Textra C API integration instead of copying full system font files into memory during HarfBuzz shaping.
- Build Windows standard and DevTool runtime ZIPs with GN `lynxtron_dist_zip` and clean up default app launcher startup.
- Update the bundled Lynx revision from `400684b07210` to `68a42673034e` and `lynx-textra` from `23b675470cf0` to `24b80df86aac`.
