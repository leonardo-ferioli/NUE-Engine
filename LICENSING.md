# Licensing

NUE Engine has two licences. Which one applies depends on what you ship.

| You are | Licence | Cost |
|---|---|---|
| Building something open: a community port, a mod, a tool, research | [GNU Affero General Public License, version 3](LICENSE) | Free |
| Shipping a game or a product that is not released under the AGPL | Commercial licence | Paid |

Copyright (C) 2026 Leonardo Ferioli.

This page explains the two licences in plain words. It is a summary: the text of [LICENSE](LICENSE), and for the commercial licence
the signed agreement, are what count.

## The open licence: AGPL-3.0

SPDX identifier: `AGPL-3.0-only`, with the [additional permission](#additional-permission-for-vendor-runtimes) below.

You may use, study, change and share NUE Engine. In return, what is built on it stays open:

- A program that contains or links NUE Engine is one work with it. If you give that program to someone, you offer them its complete
  corresponding source under the AGPL-3.0.
- If you run such a program for other people over a network, a game streaming service for example, those people get the same offer.
- The copyright and licence notices stay in place.

## Additional permission for vendor runtimes

Upscalers and frame generators come from GPU vendors as closed runtimes. So that an open build of a game can use them and still be
shared, the AGPL-3.0 of NUE Engine carries this permission:

> **Additional permission under GNU AGPL version 3 section 7**
>
> If you modify NUE Engine, or any covered work, by linking or combining it with a vendor runtime listed below, in the unmodified form
> its vendor distributes, containing parts covered by the terms of that vendor's licence, the licensors of NUE Engine grant you
> additional permission to convey the resulting work. The Corresponding Source of the resulting work need not include the source of
> the vendor runtime.

Vendor runtimes:

- NVIDIA: DLSS, NGX, Streamline, Reflex and RTX Remix runtimes
- Intel: XeSS and Xe Low Latency runtimes
- AMD: FidelityFX SDK runtimes (FSR, Anti-Lag)
- Qualcomm: Adreno Neural Fusion runtime

The permission covers those runtimes and nothing else. The rest of the work, the game's own code included, stays under the AGPL-3.0,
and each vendor's terms still apply to its runtime. Frameworks that are part of the operating system, such as Apple MetalFX, are
System Libraries under the AGPL and need no permission.

## The commercial licence

For studios and publishers that keep their source closed, that publish on a store or a console whose terms do not allow AGPL software,
or that run NUE in a service whose source stays private. It replaces the obligations of the AGPL with the terms of an agreement, per
product or per company.

To ask for one, open an issue in this repository with the title "Commercial licence", or write to the maintainer through
[GitHub](https://github.com/leonardo-ferioli).

## Code from other projects

NUE Engine includes and builds on code from other projects. That code keeps its own licence under both licences of NUE: the commercial
licence covers NUE's own code and nothing else. Every piece is listed with its origin, version and licence:

- [Graphics](docs/THIRD_PARTY_GFX.md)
- [Upscaling](src/upscale/THIRD_PARTY_NOTICES.md)
- [Audio](docs/THIRD_PARTY_AUDIO.md)
- [Textures](docs/THIRD_PARTY_TEXTURE.md)
- [Assets](docs/THIRD_PARTY_ASSETS.md)
- [DirectSound](docs/THIRD_PARTY_DSOUND.md)
- [Win32](docs/THIRD_PARTY_WIN32.md)
- [Xbox 360](docs/THIRD_PARTY_X360.md)

Three kinds of code in that list are not permissive and are worth knowing about:

- **Tools under the GPL and LGPL.** The PowerPC disassembler (GPL-2.0-or-later) and the LZX decoder (LGPL-2.1) of the Xbox 360 tools.
  They are part of the developer tools and are never linked into a game.
- **Number tables that come from LGPL trees.** The XMA and WMA tables and the EFX reverb presets in the audio module. They are flagged
  in the audio register.
- **Vendor runtimes.** The upscaling runtimes of Intel and Qualcomm that are in the repository are unmodified binaries under their
  vendors' terms, and so are the ones a game may add (NVIDIA DLSS, AMD FidelityFX). NUE runs without them, and the
  [additional permission](#additional-permission-for-vendor-runtimes) lets an open build that loads them be shared.

## Games

NUE Engine contains no game. Neither licence gives anyone rights to the code or the data of a game, to console firmware or to a
console SDK.

## Contributions

Contributions are published under the AGPL-3.0, like the project. So that NUE can go on offering both licences, a contributor also lets
the copyright holder license the contribution under other terms. The exact wording is in [CONTRIBUTING.md](CONTRIBUTING.md#licence-of-your-contributions).
