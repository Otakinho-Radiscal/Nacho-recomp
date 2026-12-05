<div align="center">

# nacho-recomp

### Doritos Crash Course · Xbox 360 → PC

[![License: GPL v3](https://img.shields.io/badge/license-GPL--3.0-29e3ff?style=for-the-badge)](LICENSE)
[![ReXGlue](https://img.shields.io/badge/ReXGlue-v0.13.0-ff7a18?style=for-the-badge)](https://github.com/rexglue/rexglue-sdk)
![Platform](https://img.shields.io/badge/platform-Windows-c03cff?style=for-the-badge)
![Status](https://img.shields.io/badge/status-playable-3ddc84?style=for-the-badge)

**English** · [Português](README.pt-BR.md)

*Doritos Crash Course (Xbox 360 / XBLA, 2010), statically recompiled to run natively on PC, avatars included.*

</div>

---

## Contents

- [About](#about)
- [Features](#features)
- [How avatars work](#how-avatars-work)
- [Getting started](#getting-started)
- [Project layout](#project-layout)
- [Tools](#tools)
- [Roadmap](#roadmap)
- [Credits](#credits)
- [License](#license)

## About

**nacho-recomp** is a native PC port of *Doritos Crash Course*, the free Xbox Live Arcade obstacle course game
where you play as your own Xbox Avatar. The game's PowerPC code is translated ahead of time into C++ with the
[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) and compiled into a regular x86-64 executable. There is no
emulator and no JIT: the ReXGlue runtime provides the Xbox 360 kernel, XAM, GPU, audio and input on top of the PC.

The repository holds no game files. You bring your own copy of the game.

## Features

- 🔺 **Native build**: 26,011 PowerPC functions translated to C++, no emulator involved
- 🧍 **Your Xbox 360 avatar**: read from your profile and built from the console's own avatar asset pack
- 🎮 **Controllers**: Xbox and PS4 pads through SDL3
- 🖥️ **Direct3D 12 and Vulkan** renderers, with resolution scaling
- 🛠️ **Reverse engineering kit**: STFS, XEX and `data.pak` extractors, an RTTI map of 632 engine classes and a
  Ghidra script

## How avatars work

The game links Microsoft's `XAVATAR` library, which asks the console's system software for the signed-in
profile's avatar. On PC, nacho-recomp answers those
requests itself:

```mermaid
flowchart LR
    subgraph game ["Doritos Crash Course (recompiled)"]
        mgr["AVATARMODELMANAGER"] --> lib["XAVATAR library<br/>(XDK, linked into the game)"]
    end
    lib -- "XamAvatar*" --> hooks["nacho-recomp<br/>avatar hooks"]
    lib -- "LDI* (LZX)" --> hooks
    hooks --> manifest[("manifest.bin<br/>your profile's avatar")]
    hooks --> pack[("AvatarAssetPack.toc<br/>1,282 parts + animations")]
    mgr --> pak[("data.pak<br/>gameplay animations")]

    classDef code fill:#1a0d3d,stroke:#29e3ff,color:#ffffff
    classDef data fill:#2c1609,stroke:#ff7a18,color:#ffd0a0
    class mgr,lib,hooks code
    class manifest,pack,pak data
```

## Getting started

### Requirements

- Windows 10/11 x64 with **Visual Studio 2026**: *Desktop development with C++* and *C++ Clang Compiler for
  Windows* (Clang 20 or newer)
- CMake 3.25+, Ninja, Git and Python 3
- Your own **Doritos Crash Course** XBLA package (title ID `58410A71`)
- For avatars: the Xbox 360 **system update 17559** (USB) and your **profile** from the console's hard drive

### 1. Prepare a shell

```powershell
. .\dev-shell.ps1
```

It loads the Visual Studio developer shell, puts Clang on the PATH and removes MSYS2/devkitPro/Cygwin from it.

### 2. Build the ReXGlue SDK (once)

```powershell
git clone --recursive --branch v0.13.0 https://github.com/rexglue/rexglue-sdk.git
cd rexglue-sdk
cmake --preset win-amd64
cmake --build out/build/win-amd64 --target install
cd ..
```

### 3. Extract the game

```powershell
python tools\stfs_extract.py "<path to your 58410A71 package>" assets
```

### 4. Build

```powershell
cmake --preset win-amd64
cmake --build --preset win-amd64-release
```

The build runs `rexglue codegen` and then compiles all of the generated C++, so the first one takes a while.
For faster iteration, configure with `-DREXGLUE_RECOMP_OPTIMIZATION=O1`.

### 5. Set up your avatar (optional)

```powershell
python tools\prepare_avatar.py --package "<update>\$SystemUpdate\FFFE07DF00000002" --profile "<profile E000...>"
```

This writes `avatar/AvatarAssetPack.toc` and `avatar/manifest.bin`. Without them, players get random avatars.

### 6. Play

```powershell
out\build\win-amd64\Release\dcc.exe --title.game_root=assets
```

Useful options: `--gpu.driver=vulkan`, `--gpu.resolution_scale_x=2 --gpu.resolution_scale_y=2`,
`--log.level=debug`.

## Project layout

```
nacho-recomp/
├── src/
│   ├── main.cpp            app entry point
│   ├── dcc_hooks.cpp       game hooks (REX_HOOK / REX_DETOUR)
│   └── avatar/             XamAvatar* and LDI* exports (adapted from Kixenia)
├── thirdparty/mspack/      libmspack (LZX decoder)
├── tools/                  STFS / XEX / pak extractors, call graph, prepare_avatar.py
├── re/                     RTTI class map, import list, Ghidra script
├── docs/                   reverse engineering notes (pt-BR)
├── dcc_manifest.toml       codegen settings (includes one manual jump table)
└── dev-shell.ps1           Windows build shell
```

`assets/`, `avatar/`, `dumps/`, `rexglue-sdk/`, `generated/` and `out/` are local only and ignored by git.

## Tools

| Script | What it does |
|---|---|
| `tools/stfs_extract.py <package> <out>` | Extracts STFS packages (CON / LIVE / PIRS) |
| `tools/xex_info.py default.xex` | Shows XEX headers: sections, imports, XDK libraries, compression |
| `tools/xex_unpack.py` + `tools/lzxdec.c` | Decrypts and decompresses the XEX into a memory image |
| `tools/pak_extract.py data.pak <out> [--list]` | Extracts the game's `data.pak` (LZMA) |
| `tools/callgraph.py generated/default callers <func>` | Finds the callers of a function in the generated C++ |
| `tools/prepare_avatar.py` | Builds the `avatar/` folder from the system update and a profile |
| `re/ghidra_apply_rtti_names.py` | Names virtual functions in Ghidra from the RTTI map |

## Roadmap

- [x] Recompile, build and boot to the menus
- [x] Gameplay with controller support
- [x] Xbox 360 avatars from the player's profile
- [ ] Profile selector (gamertag, XUID and avatar per player; import Xbox 360 profiles)
- [ ] Avatar creator (system pack catalog, colors, height and weight)
- [ ] Split screen with each controller's own avatar
- [ ] Enhancements: resolution, widescreen, frame rate
- [ ] Modding: Lua scripts, `.wbr` templates, loose files under `data\`
- [ ] Portuguese (pt-BR) translation

## Credits

- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) and its contributors, built on the
  [Xenia](https://xenia.jp) project
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) by hedge-dev, which pioneered modern Xbox 360 recompilation
- [Kixenia](https://github.com/davicarlos/kixenia) by davicarlos, whose avatar research and code power `src/avatar/`
- [libmspack](https://www.cabextract.org.uk/libmspack/) by Stuart Caie
- *Doritos Crash Course* by Wanako Games / Behaviour Interactive, published by Microsoft Game Studios

## License

nacho-recomp is released under the [GNU GPL v3](LICENSE). Third-party code keeps its own license:

| Folder | Origin | License |
|---|---|---|
| `src/avatar/` | adapted from Kixenia / Xenia | BSD (`src/avatar/LICENSE.kixenia`) |
| `thirdparty/mspack/` | libmspack | LGPL-2.1 (`COPYING.LIB`) |
| SDK (dependency, not included) | ReXGlue SDK | BSD-3-Clause |

### Legal

This repository contains **no** game or Xbox 360 system files: no `default.xex`, no `data.pak`, no recompiler
output, no compiled executables and no avatar assets. You need your own copy of Doritos Crash Course and, for
avatars, the Xbox 360 system update and your own profile.

Doritos Crash Course and Doritos are property of their respective owners (Frito-Lay, Microsoft, Wanako Games /
Behaviour Interactive). nacho-recomp is a fan project with no affiliation with any of them.
