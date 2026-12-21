<div align="center">

<h1>
  <a href="https://lynxjs.org/lynxtron/"><picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://lynxjs.org/assets/lynxtron/lynxtron-icon-dark.svg" />
    <img width="32" height="32" align="absmiddle" alt="Lynxtron homepage" src="https://lynxjs.org/assets/lynxtron/lynxtron-icon-light.svg" /></picture></a>
  &thinsp;Lynxtron
</h1>

[![Apache licensed](https://img.shields.io/badge/License-Apache--2.0-cyan?logo=apache)](https://github.com/lynx-family/lynxtron/blob/main/LICENSE)
[![Latest release version](https://img.shields.io/github/v/release/lynx-family/lynxtron.svg)](https://github.com/lynx-family/lynxtron/releases)
[![Build status](https://img.shields.io/github/actions/workflow/status/lynx-family/lynxtron/release.yml?branch=main)](https://github.com/lynx-family/lynxtron/actions)
[![X (formerly Twitter) URL](https://img.shields.io/twitter/url?url=https%3A%2F%2Fx.com%2Flynxjs_org&style=social&label=Lynx)](https://x.com/lynxjs_org)
[![Discord](https://img.shields.io/discord/1345754526174543964?logo=discord&style=social&label=Lynx)](https://discord.gg/mXk7jqdDXk)

Build desktop applications with Lynx.

</div>


## Content
- [About Lynxtron](#about-lynxtron)
- [Documentation](#documentation)
- [How to Use Lynxtron](#how-to-use-lynxtron)
- [How to Contribute](#how-to-contribute)
- [Discussions](#discussions)
- [Credits](#credits)
- [License](#license)

## About Lynxtron

Lynxtron is an open-source framework inspired by Electron’s vision of uniting Node.js and Chrome technologies—reimagined as a fusion of Node.js with Lynx, empowering developers to build powerful desktop applications from familiar web skills. It inherits the flexibility of cross-technology integration while elevating performance, extensibility, and inter-process communication to new heights.
- **⚡ Light-weight and Fast.** Electron-like app framework with a lightweight UI renderer powered by Lynx.
- **🛠️ Natively Extensible.** Extend the renderer’s capabilities with custom native modules via UI/texture extension C-APIs and Node-API.
- **🔗 Multiplatform.** With Lynx, your UI runs across platforms—including the Web—and can be ported to new hosts with minimal effort.


## Documentation
You can find documentation for Lynxtron on [lynxjs.org/lynxtron](https://lynxjs.org/lynxtron/).

## How to Use Lynxtron

### Quick Start
Create a new Lynxtron desktop project using `@lynx-js/create-lynxtron`:

```bash
npm create @lynx-js/lynxtron@latest my-app
cd my-app
npm install
npm run dev
```

See the [Getting Started guide](https://lynxjs.org/lynxtron/) for more details, or [BUILD.md](BUILD.md) to build Lynxtron from source.

### Requirements
- Node.js 22 (`>= 22.18.0`), Node.js 24, or Node.js 26.
- We recommend using macOS and Windows as the development operating system. If you need assistance, please file an issue, and we will be more than happy to help you address it.

## How to Contribute
### [Code of Conduct][coc]
We are devoted to ensuring a positive, inclusive, and safe environment for all contributors. Please find our [Code of Conduct][coc] for detailed information.

[coc]: CODE_OF_CONDUCT.md

### [Contributing Guide][contributing]
We welcome you to join and become a member of Lynxtron Authors. It's people like you that make this project great.

Please refer to our [contributing guide][contributing] for details.

[contributing]: CONTRIBUTING.md

## Discussions
Bugs and feature requests are filed in [GitHub Issues](https://github.com/lynx-family/lynxtron/issues).

Large discussions and proposals are discussed in [GitHub Discussions](https://github.com/lynx-family/lynxtron/discussions).

You are always very welcome to join the [Discord Channel](https://discord.gg/mXk7jqdDXk) and meet others who are enthusiastic about making Lynxtron great.

## Credits
The design of some APIs and some implementations in Lynxtron have been inspired by and referenced from the following outstanding projects. Their innovative designs and solutions have been invaluable in shaping Lynxtron:
- [chromium](https://chromium.googlesource.com/chromium/)
- [electron](https://github.com/electron/electron)
- [nodejs](https://github.com/nodejs/node)

We respect the intellectual property rights of all these projects and adhere to relevant open-source licenses and usage guidelines.

## [License][license]
Lynxtron is Apache licensed, as found in the [LICENSE][license] file.

[license]: LICENSE
