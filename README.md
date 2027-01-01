[Leia o README em português aqui! / Read the README in Portuguese here!](README.pt-BR.md)

<!-- Logo: docs/images/logo.png -->

# OverRosa

[![CI](https://github.com/TheGreatVulpzin/OverRosa/actions/workflows/ci.yml/badge.svg)](https://github.com/TheGreatVulpzin/OverRosa/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/TheGreatVulpzin/OverRosa)](https://github.com/TheGreatVulpzin/OverRosa/releases)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
![Language: C](https://img.shields.io/badge/language-C-A8B9CC?logo=c&logoColor=white)
![Platform: Windows x86](https://img.shields.io/badge/platform-Windows%20x86-lightgrey)
![Last commit](https://img.shields.io/github/last-commit/TheGreatVulpzin/OverRosa)

### A custom Sub Rosa client with mods!!

Heyy! OverRosa is a custom client for Sub Rosa 0.24, based on [OpenSubRosa](https://github.com/TheGreatVulpzin/OpenSubRosa24).

There is now support for custom mods, either client-side or provided by the server, that add custom content, such as maps, models, textures, sounds, and more!!

Currently, we only have the skeleton, but we are working towards having a strong and cool base for mods and more, that connects directly through the SubVulpes system!

![The join screen, with the mods and plugins of the server](docs/images/join-mods.png)

## What's in It?

- **Better Server Joining:** Before joining you can see some stuff about the server, such as the mods and more information!!
- **Bare mod support:** Well, you can have some kind of mod for now!
- **Server Sync:** Now the server can sync the maps with your client!!!

![The Mod Manager](docs/images/mod-manager.png)

### Coming Next

Some cool features that are already in the code, but not in a release yet:

- New guns, items and cars made by mods.
- Custom model support, for items and entities!
- Effects, texts, sounds and more!!
- Some cool optimizations from OSR.

And soon, Lua support for more elaborate mods!

![Three guns made by mods](docs/images/demo-guns.gif)

## Quick Start

### Just Want to Play?

1. Download the latest client (`OverRosa-client-<version>.zip`) from [Releases](https://github.com/TheGreatVulpzin/OverRosa/releases).
2. Extract the zip into a new folder.
3. Open `opensubrosa_client.exe`.
4. Click **Join** and pick a server. If it has mods, choose what you want and click **Join** again.

You don't need the original game, the zip already has everything.

## Development

- [How to Build](CONTRIBUTING.md#build-and-test)
- [How to Pack a Mod](docs/pack.md)
- [How to Convert a Model](docs/model-convert.md)
- [Example Mod](examples/demo-guns/README.md)
- [Extended Documentation](docs/README.md)
- [How to Contribute](CONTRIBUTING.md)

## Related Projects

| Project | Description |
| --- | --- |
| [OpenSubRosa](https://github.com/TheGreatVulpzin/OpenSubRosa24) | The recompiled game and server that OverRosa is based on. |
| [SubVulpes](https://github.com/TheGreatVulpzin/SubVulpes) | Server base with plugins and admin tools. |
| [SubVulpes Workshop](https://github.com/TheGreatVulpzin/SubVulpes-Workshop) | The repo where plugins and mods for SubVulpes are stored! |

## License

OverRosa is licensed under the GNU General Public License v3.0. See [LICENSE](LICENSE) for details.

The libraries and the other things we used are in the [Credits](CREDITS.md).

## Disclaimer

Sub Rosa was created by Cryptic Sea. OverRosa and related projects are unofficial and fan-made, with code decompiled from the original game. Cryptic Sea does not endorse them or have anything to do with them.

However, the downloads do include original game files. Those belong to Cryptic Sea, and our license doesn't cover them.

## AI Disclaimer

This repository was created with the help of OpenAI Codex, Claude Code and DeepSeek Harness for the code and the instrumentation. Howeverrr, I had to give the AI a lot of guidance to get what I wanted...
