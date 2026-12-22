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
- [Troubleshooting](#troubleshooting)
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

nacho-recomp is developed with AI assistance (Anthropic's Claude). Every change is reviewed and tested by the
maintainer before it goes in.

## Features

- **Native build**: 26,011 PowerPC functions translated to C++, no emulator involved
- **Launcher**: a window in the style of the Xbox 360's 2008 dashboard that finds your packages, prepares the
  game's files, builds the port and starts it, with no terminal; your avatar stands beside its tiles in 3D, and its
  avatars screen turns any profile's avatar round, closer, and tries on the game's avatar awards; **System →
  Update** finds a new version on GitHub and installs it in the same folder
- **Your Xbox 360 avatar**: read from your profile and built from the console's own avatar asset pack
- **Avatar editor**: press **F6** (or **Back + Y** on the controller) in game to change your avatar, with
  a 3D preview, and the game swaps it in on the spot
- **Profiles**: a "Who's playing?" screen when the game starts; each profile has its own gamertag, XUID, avatar,
  saves and achievements, and Xbox 360 profiles can be imported
- **Gamer pictures**: each profile shows its avatar or a gamer picture, picked in the guide from the pictures every
  Xbox 360 came with (taken from your system update) and the two the game awards, which pop up when you earn them
- **The guide**: the controller's **Guide** button (or **F1**) opens a port menu in the style of the Xbox 360
  guide, with blades to flip through with LB and RB: resume, achievements and avatar awards, leaderboards, the
  gamer picture, the avatar editor, local players, video, controls and audio settings, and quit. Achievements pop
  up at the bottom of the screen in the same style, and with `tools/prepare_sounds.py` the guide plays the
  console's own sounds
- **Local leaderboards**: the guide's **Leaderboards** blade ranks every profile's best time of each of the game's
  15 levels (USA, Europe and Japan), read from the progress they saved, since the game's own leaderboards need
  Xbox LIVE
- **Achievements**: the game's 12 achievements (15 with the second title update) unlock and are saved; its
  *Achievements* button opens them in the guide (the SDK's list is on F7)
- **Title updates and DLC**: either of the game's two title updates is applied before recompiling, and the *City Lights* DLC
  installs from a folder; the update's avatar awards (a Union Jack hat and a helicopter) pop up when you earn
  them and show up in the avatar editor
- **Progress saved between races**: an improved best time is written a few seconds after the finish line, once
  the celebration is over, or sooner if you leave the results first, so closing the game no longer loses the
  races since the last visit to the main menu
- **Controllers**: Xbox and PS4 pads through SDL3, and the keyboard as player 1's controller (WASD or the
  arrows, Space jumps, Shift runs), with every key changed in the guide
- **Local multiplayer**: the game's split screen for 2 to 4 players, with a controller each or with the
  keyboard as one of them; each player signs in with a profile of their own (gamertag, avatar and saves) in the
  guide's **Players** blade, or when the game asks for it
- **Direct3D 12 and Vulkan** renderers, with resolution scaling
- **Reverse engineering kit**: STFS, XEX and `data.pak` extractors, an RTTI map of 632 engine classes and a
  Ghidra script

## How avatars work

The game links Microsoft's `XAVATAR` library, which asks the console's system software for the signed-in
profile's avatar. On PC, nacho-recomp answers those requests itself. When the avatar editor saves, it sends the
game the console's "avatar changed" notification (`XN_SYS_AVATARCHANGED`), and the game asks for the avatar
again:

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
    editor["Avatar editor<br/>(F6)"] -- saves --> manifest
    editor -. "XN_SYS_AVATARCHANGED" .-> mgr

    classDef code fill:#1a0d3d,stroke:#29e3ff,color:#ffffff
    classDef data fill:#2c1609,stroke:#ff7a18,color:#ffd0a0
    class mgr,lib,hooks,editor code
    class manifest,pack,pak data
```

## Getting started

### System requirements

| | Minimum (estimated) | Recommended (tested) |
|---|---|---|
| **System** | Windows 10 64-bit | Windows 11 64-bit |
| **Processor** | Intel Core i5-4460 or AMD Ryzen 3 1200 | Intel Core i5-12400 or AMD Ryzen 5 5600 (tested on an i5-13450HX and an i5-14450HX) |
| **Memory** | 8 GB | 16 GB |
| **Graphics** | NVIDIA GeForce GTX 750 Ti or AMD Radeon RX 460 | NVIDIA GeForce RTX 3050 (tested) or AMD Radeon RX 5500 XT |
| **Storage** | 2 GB for the game and its build, and about 10 GB for Visual Studio | The same, on an SSD |
| **First build** | About 10 minutes | About 2½ minutes |

What the parts need to support:

- **Processor:** 64-bit x86 with SSE4.1, which every ReXGlue program is built for. Intel has it since the Core 2
  of 2008 (Penryn) and AMD since the FX of 2011 (Bulldozer); the Phenom II doesn't. AVX isn't needed. The build
  compiles a file per thread at once, so fewer threads make a longer first build.
- **Graphics:** DirectX 12 with feature level 11_0, which the renderer asks for. NVIDIA has it since the GeForce
  600 (Kepler), AMD since the Radeon HD 7000 (GCN) and Intel since the 4th-generation Core's HD Graphics (Haswell),
  but integrated graphics of those years are too slow to play (below).
- **Memory:** each compiler at work takes about 0.3 GB, and the build runs as many as the processor has threads,
  plus two. When memory runs out, the launcher builds again with fewer at a time.

Tested so far:

| PC | First build | Game |
|---|---|---|
| Intel Core i5-14450HX, 16 GB, NVIDIA GeForce RTX 5050 | 1 min 13 s | |
| Intel Core i5-13450HX, 16 GB, NVIDIA GeForce RTX 3050 6 GB | 2 min 20 s | 60 fps |
| Intel Core i5-6300HQ (4 threads), Intel HD Graphics 530 | 9 min | 9 to 11 fps: too slow to play |

The minimum is an estimate from what the build and the renderer need, and from these PCs. On integrated graphics,
try **Render path → Fast** in the guide's Video blade. If you play on something else, tell us how it went in an
[issue](https://github.com/Otakinho-Radiscal/Nacho-recomp/issues).

### What you need

- Windows 10/11 x64 with **Visual Studio 2026**: *Desktop development with C++* and *C++ Clang Compiler for
  Windows* (Clang 20 or newer). The game's code is turned into C++ and compiled on your PC: a compiled game can't
  be shared, so each player builds their own. Without it, the launcher's **Build → Compiler** opens Microsoft's
  installer with these already selected (the Build Tools, without the IDE): you accept Microsoft's license there
  and click Install. Nothing of Microsoft's comes with nacho-recomp.
- Your own files, from your own Xbox 360:

| What | Where it is on the console | What it gives |
|---|---|---|
| **Doritos Crash Course** (title ID `58410A71`), needed | `Content\0000000000000000\58410A71\000D0000\` | The game |
| One of its two title updates, the second if you have it | `Content\0000000000000000\58410A71\000B0000\` | Saves to a file, the avatar awards and the City Lights DLC; the second also the DLC's three achievements |
| The *City Lights* DLC | `Content\0000000000000000\58410A71\00000002\` | London and Vegas (needs a title update) |
| The **system update 17559** (the USB one, `$SystemUpdate`) | Microsoft's offline system update | The avatar parts, the guide's sounds, the console's gamer pictures |
| Your **profile** (`E000...`) | `Content\E000...\FFFE07D1\00010000\` | Your avatar, gamer picture, XUID and achievements |

Without the system update the players get random avatars, the guide has no sounds and the only gamer picture is
the avatar's; without a profile you make one in the game.

The files by name, as they are on the console. The launcher knows a package by what is inside it, so a copy that
was renamed works too.

| What | File |
|---|---|
| The game | `58410A71\000D0000\AC156E0F6A8E78FA306375D57C1210050E46DE4E58` |
| The second title update (version 0.0.2.2) | `58410A71\000B0000\tu00000001_00000000` |
| The first title update (version 0.0.1.2) | `58410A71\000B0000\tu00000002_00000000` |
| The City Lights DLC | `58410A71\00000002\5C5E4648EC4191422AD927380710447E3968017158` |
| The system update: sounds and gamer pictures | `$SystemUpdate\su20076000_00000000` |
| The system update: avatar parts | `$SystemUpdate\FFFE07DF00000002` |
| Your profile | `FFFE07D1\00010000\E000...`, named after your profile's XUID |

The title updates' names go the other way from their order: `tu00000002` is the first one. With both, the launcher
applies the second, whatever the names; it reads the version each one brings the game to.

**Region:** the port was made from the World release, and its XEX is marked for every region (`0xFFFFFFFF`). A copy
from a console of any region should work, and nothing in the port checks the region.

nacho-recomp never needs a NAND dump, a keyvault, the console's keys or a Microsoft account, and nobody should
ever ask you for them. Keep them to yourself.

### With the launcher

1. From [Releases](https://github.com/Otakinho-Radiscal/Nacho-recomp/releases), get
   `nacho-recomp-<version>-setup.exe` and install it, or get the zip and unpack it. Either way, use a folder of
   yours on a drive with about 2 GB free, not *Program Files*: the game's files, the profiles, the saves and the
   build all go into it.
2. Open **nacho-recomp**. In **Game files**, **Look in a folder**: pick your console's drive, a USB stick or a
   folder with your copies (or drop it on the window). It lists what it found; type your profile's gamertag when
   it found a profile (the package doesn't have it), and press **Prepare**: it extracts the game, applies the title
   update, copies the DLC, takes out the avatar parts, sounds and pictures, and imports the profile.
3. **Build now**. The first build turns the whole game into C++ and compiles it: from about 1¼ minutes (an
   i5-14450HX with 16 GB of RAM) to 2½ (an i5-13450HX), longer on slower PCs. The launcher shows how long is left.
   Later builds are quick.
4. **Play**.

The release brings the ReXGlue SDK already built and its own Python. Two packages come from PyPI the first time
they are needed: cryptography, which decrypts the title update in seconds rather than minutes (about 4 MB), and
PyAV, for the guide's sounds (about 40 MB).

**Updates.** When the launcher opens it asks GitHub for the newest release. **System → Update** then shows it:
A downloads its installer (its SHA-256 checked against GitHub's) and closes the launcher, and the installer puts
the new version in the same folder, keeping the game's files, the profiles, the saves and the settings. Windows
may warn about the installer, as it isn't signed. The next build after an update is from scratch. A folder that is
a copy of the repository is updated with `git pull` instead.

Everything the launcher's commands print also goes to `logs/` in the folder (`prepare.log`, `build.log`), so a
step that failed can be read whole. When the compiler crashes in the middle of the build, which is most often a
computer running out of memory with several of the game's big files compiling at once, the launcher tries again
by itself with fewer files at a time.

### By hand

The launcher runs these steps. To run them yourself, you need CMake 3.25+, Ninja, Git and Python 3 as well.

#### 1. Prepare a shell

```powershell
. .\dev-shell.ps1
```

It loads the Visual Studio developer shell, puts Clang on the PATH and removes MSYS2/devkitPro/Cygwin from it.

#### 2. Build the ReXGlue SDK (once)

```powershell
.\tools\build_sdk.ps1
```

It downloads ReXGlue v0.13.0 into `rexglue-sdk\` (that release only, without its history), applies the patches in
`patches\rexglue-sdk\` and builds only what the port needs: the Release configuration, without the SDK's unit
tests, the Tracy profiler or the `.pdb` debug files. To debug or profile the port, `.\tools\build_sdk.ps1 -Full`
also builds Debug and RelWithDebInfo, with Tracy and the `.pdb` files; it takes about three times as long and is
about ten times bigger. `-Prune` deletes the SDK's build folder once it is installed (the port uses
`rexglue-sdk\out\install`), so the next SDK build starts over.

The first patch lets the game see the gamertag and XUID of the profile you pick (ReXGlue has one fixed "User"
profile). The second fixes saving with the title update: ReXGlue read the save's name after the game had
already reused the memory that held it. The third lets the keyboard pad take Shift, Ctrl and Alt as keys on
their own, and keeps a held one from blocking the other keys (running with Shift while jumping with Space). The
fourth makes the keyboard a player of its own (`hid.mnk_user`). The fifth answers a profile setting that was never
written as a console does, with its type and no data: without it the game read its save with a copy of the wrong
setting, past the end of its buffer, which overwrote player 2's data. The sixth signs in players 2 to 4 with
profiles of their own. After pulling a new patch, run `.\tools\build_sdk.ps1` again: it applies only the new
ones.

#### 3. Extract the game

```powershell
python tools\stfs_extract.py "<path to your 58410A71 package>" assets
```

Then extract the achievement names and icons for the achievements screen:

```powershell
rexglue-sdk\out\install\win-amd64\bin\rexglue.exe init achievements assets\default.xex assets\metadata
```

#### 4. Build

```powershell
cmake --preset win-amd64
cmake --build --preset win-amd64-release
```

The build runs `rexglue codegen` and then compiles all of the generated C++, so the first one takes a while
(about 1¼ minutes on an i5-14450HX with 16 GB of RAM, 2½ on an i5-13450HX).
For faster iteration, configure with `-DREXGLUE_RECOMP_OPTIMIZATION=O1`.

#### 5. Set up avatars and profiles (optional)

```powershell
python tools\prepare_avatar.py --package "<update>\$SystemUpdate\FFFE07DF00000002" --profile "<profile E000...>"
```

This writes `avatar/AvatarAssetPack.toc`, the parts every avatar is built from, and `avatar/manifest.bin`, your
profile's avatar. Without them, players get random avatars.

When the game starts it asks who's playing. Pick a profile or make one (its avatar is random, except for the first,
which gets `avatar/manifest.bin`). Profiles live in `profiles/<gamertag>/`. The first profile to play also takes the progress,
achievements and saves the game kept before there were profiles. To bring an Xbox 360 profile with its
XUID, avatar and Doritos Crash Course achievements:

```powershell
python tools\import_profile.py "<profile E000...>" --gamertag "<your gamertag>"
```

The gamertag can't be read from the package (it's in the profile's encrypted Account file), so pass it with
`--gamertag`. The import brings the profile's gamer picture too; `--picture-only` gives it to a profile imported
before. To skip the "Who's playing?" screen, set the environment variable `DCC_PROFILE` to a gamertag.

To change the avatar, press **F6** (or **Back + Y**) while playing. The editor follows the Xbox 360 one (*My
features*, *My style*, *Choose a new avatar*) and works with the controller, the keyboard (arrows, Enter, Esc,
Ctrl+Z, Q/E to turn) or the mouse. *Save and exit* writes the profile's `manifest.bin`; the first save
keeps the old file as `manifest.orig.bin`. Saved outfits go in the profile's `outfits/`. The game's controls are paused while the
editor is open.

The guide (the controller's **Guide** button, or **F1**) plays the console's own sounds when they are in `sounds/`.
They come from the same system update:

```powershell
python tools\prepare_sounds.py --package "<update>\$SystemUpdate\su20076000_00000000"
```

The sounds are XMA, so the script needs PyAV (`pip install av`) or `ffmpeg` on the PATH. Without them the guide is
silent. On Windows, the Xbox Game Bar takes the Guide button by default: turn off *Open Xbox Game Bar using this
button on a controller* in Settings → Gaming → Xbox Game Bar, or use F1. In the guide, LB and RB (or Page Up and
Page Down) flip the blades, A selects, B goes back and Y quits the game (after asking).

The guide's **Video** blade has the full screen and its mode (borderless or exclusive), the resolution of the
window or of the exclusive full screen, the render resolution (up to 4 times the console's), anti-aliasing (FXAA),
texture filtering, vertical sync, the render path (fast or accurate) and the graphics API (Direct3D 12 or Vulkan);
under each option, a line says what it does. **Settings** has the volume, the vibration and the guide's sounds.
They are kept in `dcc.toml`, in the port's folder; if the game stops starting after a change, the launcher's
**System → Reset game settings** puts them back to their defaults (the old ones stay in `dcc.previous.toml`).

**Keyboard.** The keyboard plays as player 1's controller, next to any controller: WASD or the arrows move (down
crouches), Space jumps, Shift runs, Esc pauses, Enter confirms and Backspace goes back. The guide's **Controls**
blade shows the keys of every button of the controller and changes them one by one: A on a button, then the new
key, which leaves any other button that had it (a mouse button works too, though the game itself doesn't use the
mouse). **Reset keys** puts the port's keys back, and *Keyboard as controller* turns it off. *Keyboard plays as*
makes it a player of its own (2 to 4), for local multiplayer with fewer controllers.

**Local multiplayer.** Plug in a controller for each player (or set *Keyboard plays as* to Player 2 and play on the
keyboard), and pick *Local Multiplayer* in the game. Each player who joins signs in, as on a console: when the game
asks, the guide opens on its **Players** blade for the controller that pressed A or Start, with the profiles under
`profiles/` that nobody plays with and *New player*, which makes a "Player 2" profile (3 or 4) the first time. Any
controller or the keyboard picks there. In the guide, RB from the first blade (the one with your gamertag) goes to
it too, to sign a player in before the game asks, change who plays as them or sign them out. Each player keeps
their own avatar, best times and saves in their profile's folder; achievements are player 1's.

*Gamer picture*, in the guide, picks what the profile shows above the guide and on the "Who's playing?" screen:
its avatar, one of the 13 pictures every Xbox 360 came with, or one of the two the game awards (locked until you
earn them). The console's pictures come from the same system update:

```powershell
python tools\prepare_gamerpics.py --package "<update>\$SystemUpdate\su20076000_00000000"
```

They go in `gamerpics/`. The choice is kept in the profile's folder (`gamerpic.txt` and `gamerpic.png`), and the
pictures the game gave in `gamerpics.txt`.

#### 6. Title update and the City Lights DLC (optional)

The *City Lights* DLC (London and Vegas courses) needs a title update. The game had two: the first (version
0.0.1.2, the package `tu00000002_00000000`) and the second (0.0.2.2, `tu00000001_00000000`), which also brings the
DLC's three achievements. Use the second if you have it. A console applies the update each time the game loads; a
recompiled game needs it before codegen, so it's applied to `default.xex` once. Take the update package from the
console's hard drive (`Content\0000000000000000\58410A71\000B0000\`) and run:

```powershell
python tools\apply_title_update.py "<path to tu00000001_00000000>"
rexglue-sdk\out\install\win-amd64\bin\rexglue.exe init achievements assets\default.xex assets\metadata
cmake --build --preset win-amd64-release
```

The first command patches `assets\default.xex` (the original stays as `assets\default.base.xex`) and puts the
update's other files in `update\`, which the game mounts as `update:`. The second picks up the new achievements.
The build notices the new version by itself: it switches to `dcc_tu_manifest.toml` (`dcc_tu1_manifest.toml` for the
first update) and generates the code in `generated\tu\` (`generated\tu1\`), so this build takes as long as the first
one. Applying the other update later starts again from the original, kept in `assets\default.base.xex`. `python tools\apply_title_update.py --revert` puts
the original game back (run the achievements command again after it).

For the DLC, copy its package (`Content\0000000000000000\58410A71\00000002\<long name>`) into a `dlc\` folder
next to `assets\`. The first time the game starts with it, it's installed into
`user\0000000000000000\58410A71\00000002\` next to `dcc.exe`; after that the copy in `dlc\` isn't needed. The
package doesn't record the purchase (a console keeps that in its licenses), so nacho-recomp tells the game the DLC
was bought: use the City Lights you own.

With the update, the game keeps its progress in a save file: the first time, it says no save was found and asks
for a storage device. Press A.

The update also awards two avatar items, a Union Jack hat and a helicopter, which come in `update\AvatarAwards`.
When the game awards one, it's kept for the profile (`avatar_awards.txt` in its folder) and listed first under
*Headwear* or *Props* in the avatar editor.

#### 7. Play

```powershell
out\build\win-amd64\Release\dcc.exe --title.game_root=assets
```

Useful options: `--gpu.driver=vulkan`, `--gpu.resolution_scale_x=2 --gpu.resolution_scale_y=2`,
`--log.level=debug`.

Run it from the port's folder, as above: the game finds `assets\`, `profiles\` and `avatar\` from there. Each
profile's unlocked achievements are saved in `user\achievements\<XUID>\58410A71.toml`, in the port's folder.

## Troubleshooting

### Logs

| What | Where | What's in it |
|---|---|---|
| The launcher | **System → Log** | All its commands said since it opened |
| Prepare, Build and the avatar awards | `logs\prepare.log`, `logs\build.log`, `logs\awards.log` | Their last run, whole; the run before is in `*.previous.log` |
| The game | `logs\dcc_001.log`, `dcc_002.log`, ... | One for each time the game runs; the highest number is the latest. The oldest go past 20 MB |
| The SDK's rexglue (achievements, code generation) | `rexglue-sdk\out\install\win-amd64\bin\logs\rexglue_001.log`, ... | One for each time it runs |
| A report | `logs\nacho-recomp-report.txt` | The version, the PC and the logs that matter, made by **Report problem** (below) |

When something fails, the launcher's message ends saying which log has all of it.

When a build fails, the launcher cleans what earlier builds left (CMake's cache, the compiled files, the generated
code) and builds once more from scratch by itself, so a build that was cut short doesn't need a clean install.
**Build → Build from scratch** does the same at any time. Cleaning never touches what the game keeps: the saves,
the profiles' game data, the DLC it installed and the shader cache in `user\`, and its settings in `dcc.toml`, both
in the port's folder. Up to 0.1.4 they were next to the game, in `out\build\win-amd64\Release\`; the game moves
them the first time it runs.

### Common errors

| Message | What to do |
|---|---|
| Visual Studio with the Clang component was not found. | In **Build**, select **Compiler**: Microsoft's installer opens with C++ and Clang selected. Or install Visual Studio 2026 with *Desktop development with C++*, and *C++ Clang Compiler for Windows* in *Individual components*. |
| Missing: ... | The **Build** channel shows what is missing: the compiler, or CMake and Ninja, which come with Visual Studio. |
| Nothing the port uses is in ... | That folder has none of the files above: pick the console drive's `Content` folder, or the folder with your copies. |
| The game is not in assets/ yet: look for it in Game files first. | **Game files → Look in a folder**, then **Prepare**, before building. |
| "..." can't be a gamertag here | Up to 15 letters, digits and spaces, starting with a letter. |
| That AvatarAssetPack.toc is of a version the port does not read. | Use the avatar parts of the system update 17559 (`FFFE07DF00000002`). |
| PyPI did not answer: is there internet? | cryptography and PyAV come from the internet the first time they are needed. Without them the title update still applies, only slower, and the guide's sounds are skipped: run **Prepare** again once online. |
| dcc.exe is open: close the game and try again. | Close the game, then build again. |
| The game closes as it starts, after a change in the guide's Video | **System → Reset game settings** in the launcher. |
| rexglue.exe stopped with an error (0xC0000005, an access violation). | Send a report (**Report problem**): it has the rexglue log and which Visual C++ runtime each program used. From 0.1.5 the release brings its own runtime next to rexglue.exe and the launcher puts one next to dcc.exe. |
| The compiler crashed even with one file at a time. | Close other programs, check that the drive has free space and build again. If it keeps happening, open an issue with `logs\build.log`. |
| assets/default.xex is version ..., which the port doesn't know | **Prepare** again with a title update the port knows (0.0.1.2 or 0.0.2.2): it starts from the original game. |
| cmake.exe stopped with an error (1). | The launcher has already cleaned and tried again from scratch. The lines just above it in the log say why, and `logs\build.log` has all of it. |
| Windows protected your PC | The installer isn't signed yet: **More info → Run anyway**. |

### Reporting a problem

When a step fails, or the game closes with an error, the launcher's message has **Y Report problem**, and
**System → Report a problem** does the same at any time. It saves `logs\nacho-recomp-report.txt` with the version,
your Windows, processor, graphics card and memory, what the folder has, and the logs that matter (that step's, or the
game's last one), with your gamertags, XUIDs and Windows user name hidden. Then it opens the folder and a new issue
on GitHub, already filled in: write what you were doing, attach the file and send it.

Without the launcher, open an [issue](https://github.com/Otakinho-Radiscal/Nacho-recomp/issues) with what you did
and what happened, the version, your processor, graphics card and memory, and the log of that step. The logs can
have your gamertag and your profile's XUID (`E000...`): replace them if you'd rather keep them to yourself.

Never attach the game's files, your profile, a NAND dump or a keyvault.

## Project layout

```
nacho-recomp/
├── launcher/               the launcher: its window (src/, SDL3 and Dear ImGui), the script that does the work
│                           (py/nacho_setup.py, running the tools) and the installer (installer/, Inno Setup)
├── src/
│   ├── main.cpp            app entry point
│   ├── autosave.cpp        saves the progress after a race improves it
│   ├── dcc_hooks.cpp       game hooks (REX_HOOK / REX_DETOUR)
│   ├── avatar/             XamAvatar* and LDI* exports (adapted from Kixenia)
│   │   └── ui/             avatar editor overlay and CPU avatar renderer
│   ├── guide/              the guide (Guide button / F1), its pop-ups and sounds
│   ├── profile/            profile store, gamer pictures and the "Who's playing?" screen
│   ├── ui/                 fonts, textures, drawing and the controller, shared by the screens
│   └── xam/                system screens the game opens (achievements)
├── patches/rexglue-sdk/    SDK patches (profiles, saves, keyboard, local players)
├── thirdparty/mspack/      libmspack (LZX decoder)
├── thirdparty/stb/         stb_image (PNG decoder, for achievement and award pictures)
├── tools/                  STFS / XEX / pak extractors, call graph, prepare_avatar.py, prepare_sounds.py, prepare_gamerpics.py, build_sdk.ps1
├── re/                     RTTI class map, import list, Ghidra script
├── docs/                   reverse engineering notes (pt-BR)
├── dcc_manifest.toml       codegen settings for the original game (one manual jump table)
├── dcc_tu_manifest.toml    codegen settings for the second title update (0.0.2.2)
├── dcc_tu1_manifest.toml   codegen settings for the first title update (0.0.1.2)
├── dev-shell.ps1           Windows build shell
└── .github/workflows/      sdk.yml: builds the patched SDK on GitHub and packs it as a zip; release.yml: packs
                            the launcher, the source, the built SDK and Python as a zip and an installer
```

`assets/`, `update/`, `dlc/`, `avatar/`, `sounds/`, `gamerpics/`, `profiles/`, `dumps/`, `rexglue-sdk/`, `generated/`, `out/`,
`launcher/python/`, `logs/`, `user/` and `dcc.toml` are local only and ignored by git.

## Tools

| Script | What it does |
|---|---|
| `tools/stfs_extract.py <package> <out>` | Extracts STFS packages (CON / LIVE / PIRS) |
| `tools/xex_info.py default.xex` | Shows XEX headers: sections, imports, XDK libraries, compression |
| `tools/xex_unpack.py` + `tools/lzxdec.c` | Decrypts and decompresses the XEX into a memory image |
| `tools/pak_extract.py data.pak <out> [--list]` | Extracts the game's `data.pak` (LZMA) |
| `tools/callgraph.py generated/default callers <func>` | Finds the callers of a function in the generated C++ (`generated/tu` with the title update) |
| `tools/prepare_avatar.py` | Builds the `avatar/` folder from the system update and a profile |
| `tools/prepare_sounds.py` | Takes the guide's sounds out of the system update into `sounds/` |
| `tools/prepare_gamerpics.py` | Takes the console's gamer pictures out of the system update into `gamerpics/` |
| `tools/import_profile.py` | Turns an Xbox 360 profile into a profile here (XUID, avatar, achievements) |
| `tools/prepare_avatar_awards.py` | Takes the game's avatar awards out of the title update into `avatar/awards/`, for the launcher |
| `launcher/py/nacho_setup.py <command>` | What the launcher runs: `status`, `toolchain`, `inspect`, `prepare`, `build`, `awards` |
| `tools/apply_title_update.py <TU package>` | Applies the title update to `default.xex` for recompiling (`--revert` undoes it) |
| `tools/build_sdk.ps1 [-Full] [-Prune]` | Downloads, patches and builds the ReXGlue SDK (lean by default) |
| `re/ghidra_apply_rtti_names.py` | Names virtual functions in Ghidra from the RTTI map |

## Roadmap

- [x] Recompile, build and boot to the menus
- [x] Gameplay with controller support
- [x] Xbox 360 avatars from the player's profile
- [x] Profile selector (gamertag, XUID, avatar, saves and achievements per profile; import Xbox 360 profiles)
- [x] Avatar editor (features, style, colours, body size, new avatars, outfits)
- [x] Both title updates and the City Lights DLC
- [x] Port menu on the controller's Guide button, styled after the Xbox 360 guide, with the achievement
  screen and pop-ups to match
- [x] Avatar award pop-ups in the guide's style
- [x] Gamer pictures: the console's and the game's, picked in the guide and shown on "Who's playing?"
- [x] A launcher that prepares the game files, builds the port and starts it, in the style of the 2008
  dashboard, with the avatars in 3D; released as an installer and a zip with a lean SDK
- [x] Keyboard as a controller, with every key changed in the guide
- [x] Local leaderboards with the best times (the DLC's levels and Hard Japan still to come)
- [x] An update button in the launcher
- [x] Local multiplayer: players 2 to 4 sign in with profiles of their own, from the guide
- [ ] Split screen with each controller's own avatar
- [ ] Online play (a PC port can't sign in to Xbox LIVE, so through a community server)
- [x] Graphics options in the guide: resolution, render resolution up to 4x, anti-aliasing, texture filtering,
  render path and graphics API (the game already runs at 60 fps)
- [ ] Modding: Lua scripts, `.wbr` templates, loose files under `data\`
- [ ] Portuguese (pt-BR) translation

## Credits

- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) and its contributors, built on the
  [Xenia](https://xenia.jp) project
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) by hedge-dev, which pioneered modern Xbox 360 recompilation
- [Kixenia](https://github.com/davicarlos/kixenia) by davicarlos, whose avatar research, editor and renderer power `src/avatar/`
- [libmspack](https://www.cabextract.org.uk/libmspack/) by Stuart Caie
- *Doritos Crash Course* by Wanako Games / Behaviour Interactive, published by Microsoft Game Studios

## License

nacho-recomp is released under the [GNU GPL v3](LICENSE). Third-party code keeps its own license:

| Folder | Origin | License |
|---|---|---|
| `src/avatar/` | adapted from Kixenia / Xenia | BSD (`src/avatar/LICENSE.kixenia`) |
| `thirdparty/mspack/` | libmspack | LGPL-2.1 (`COPYING.LIB`) |
| `thirdparty/stb/` | stb_image | MIT or public domain (in the file) |
| ReXGlue SDK (not in the repository; built, in the releases) | ReXGlue | BSD-3-Clause |
| The launcher's libraries (in the releases) | SDL3 / Dear ImGui | zlib / MIT |
| The launcher's Python (in the releases) | Python | PSF |

### Legal

This repository contains **no** game or Xbox 360 system files: no `default.xex`, no `data.pak`, no recompiler
output, no compiled executables, no avatar assets, no console sounds and no gamer pictures, and neither do the
releases, which hold the launcher, the port's source, the ReXGlue SDK and Python. You need your own copy of Doritos Crash
Course and, for avatars and the guide's sounds and pictures, the Xbox 360 system update and your own profile.

Doritos Crash Course and Doritos are property of their respective owners (Frito-Lay, Microsoft, Wanako Games /
Behaviour Interactive). nacho-recomp is a fan project with no affiliation with any of them.
