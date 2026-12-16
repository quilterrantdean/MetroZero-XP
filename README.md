<p align="center">
  <img src="assets/icon/metrozero-icon.png" alt="MetroZero app icon" width="128">
</p>

<p align="center">
  <img src="assets/logo/metrozero-logo.png" alt="MetroZero" width="520">
</p>

<p align="center">
  Play <b>Metroid: Zero Mission</b> natively on macOS, Windows and Linux.
</p>

<p align="center">
  <a href="https://github.com/sweatyeggs69/MetroZero/actions/workflows/build.yml"><img alt="Build" src="https://github.com/sweatyeggs69/MetroZero/actions/workflows/build.yml/badge.svg"></a>
  <a href="https://github.com/sweatyeggs69/MetroZero/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/sweatyeggs69/MetroZero?include_prereleases&label=release"></a>
  <a href="LICENSE"><img alt="License: MIT" src="https://img.shields.io/badge/license-MIT-blue"></a>
  <img alt="Platforms" src="https://img.shields.io/badge/platforms-macOS%20%7C%20Windows%20%7C%20Linux-5b8def">
</p>

> [!IMPORTANT]
> MetroZero does not include the game. You need your own legally dumped ROM of
> **Metroid: Zero Mission** (USA, Europe, Japan or China). MetroZero is an unofficial fan project, not affiliated with, endorsed or
> sponsored by Nintendo. Metroid and all related names are trademarks of their respective owners.

## Download

<a href="https://recomplauncher.com/game/metrozero"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg"></a>

Or get the latest version for your system from the [Releases page](https://github.com/sweatyeggs69/MetroZero/releases/latest).

RecompLauncher installs and starts MetroZero, but it does not ask for your ROM. MetroZero has its
own setup built in: the first time it opens, pick your ROM as described in Getting started below.

## Getting started

1. **Open MetroZero** and click **Choose ROM...** to pick your dump. These releases are supported,
   each as one exact dump:

   | Release                        | Game code | SHA-1                                      |
   | ------------------------------ | --------- | ------------------------------------------ |
   | USA                            | `BMXE`    | `5de8536afe1f0078ee6fe1089f890e8c7aa0a6e8` |
   | Europe                         | `BMXP`    | `0fd107445a42e6f3a3e5ce8c865f412583179903` |
   | Japan                          | `BMXJ`    | `096f07685a3dc9286e71aa0b761f233b5efa2fcd` |
   | China (iQue)                   | `BMXC`    | `4703576c63f4c279520a1cc527937a37097a2fe6` |
   | Russian translation (of USA)   | `BMXE`    | `0615be587b2fdd1db53b453da6e5f449203241cc` |

   Trimmed and overdumped files, files with a 512-byte copier header, and dumps whose header was
   rewritten by a fixer or flash-cart tool are cleaned up in memory (your file is not changed), and
   then checked against those exact dumps. Betas, other revisions and hacks are refused, and the
   launcher tells you which version you picked. Each release keeps its own saves and save states.
   MetroZero only remembers where the file is. It never copies, uploads or changes it.
2. **BIOS (optional).** No BIOS is needed. If you own a GBA BIOS dump, pick it in Settings > Game > BIOS
   to see the original boot animation.
3. **Press Play.** Next time, **Continue** picks up where you left off.

## Languages

The launcher and menus are in English, French, German, Spanish, Italian, Japanese, Simplified
Chinese and Russian. By default (**Automatic**) the language follows your game: English for the
USA release, Japanese for the Japanese release, Simplified Chinese for the Chinese release, Russian
for the Russian translation, and your system's language for the European release (English, French,
German, Spanish or Italian, the cartridge's own languages). Before you pick a ROM, your system's
language is used. Choose another language with the button at the bottom of the launcher.

Japanese, Chinese and Russian text uses a font that comes with your system (Hiragino or Heiti on
macOS, Yu Gothic, Microsoft YaHei or Segoe UI on Windows, Noto Sans CJK or DejaVu Sans on Linux). If
none is installed, Automatic stays in English.

Translations live in `assets/lang/*.po`. `python3 tools/i18n.py update` adds new texts to every file
and `python3 tools/i18n.py check` reports anything untranslated.

## Controls

| GBA      | Keyboard                  | Controller                        |
| -------- | ------------------------- | --------------------------------- |
| D-pad    | Arrow keys                | D-pad or left stick               |
| A        | X                         | A (bottom) or Y (top) face button |
| B        | Z                         | B (right) or X (left) face button |
| L / R    | A / S                     | Shoulder buttons or triggers      |
| Start    | Enter                     | Start                             |
| Select   | Backspace or Right Shift  | Back                              |

| Shortcut                | Keyboard            | Controller                |
| ----------------------- | ------------------- | ------------------------- |
| Settings menu           | F1 or Esc           |                           |
| Fullscreen              | F11                 |                           |
| Save state / load state | Page Up / Page Down | Back + R / Back + L       |
| Save to a new slot      | F9                  | Back + D-pad Up           |
| Previous / next slot    | F6 / F7             | Back + D-pad Left / Right |
| Fast forward (hold)     | Tab                 | Right stick click         |
| Rewind (hold)           | `` ` `` (backtick)    | Left stick click          |

Everything except F1, Esc and F11 can be rebound in F1 > Controls.

Button names follow your controller's layout (Xbox, PlayStation or Nintendo). Connected controllers
are printed to the terminal; if SDL doesn't know yours, add its layout to a `gamecontrollerdb.txt` in the
settings folder.

F1 > Controls also has Metroid extras, off until you set them up: a missile toggle, diagonal aim
buttons, aiming with the right stick, and a one-button Morph Ball (press to morph, again to stand up).

## Features

- **Settings menu (F1)** for display (scaling, 16:10 and 16:9 widescreen, xBRZ and HQx smoothing filters, screen effects), sound volume, controls and more.
- **Sharp at any resolution:** the launcher and menus follow your display scaling and grow with the window, from a small laptop to fullscreen 4K (Display > Menu size to adjust).
- **Keyboard and controllers**, with full remapping and controller rumble (Controls > Rumble: on or off and strength).
- **Save states**: ten slots with thumbnails. Quick save and load use Slot 1 unless you pick another.
- **Fast forward and rewind**: fast forward at 2x or 4x, rewind up to the last 10 seconds.
- **Cheats** (F1 > Cheats/Mods): unlimited health, missiles, super missiles and power bombs.
- **Auto Morph Ball** (F1 > Cheats/Mods > Mods): run into a Morph Ball tunnel and Samus rolls in on her own.
- **Redux Mode** (F1 > Cheats/Mods): optional quality-of-life tweaks, on together or one at a time: faster elevators,
  an accurate clock, bomb jumps in liquids, a Morph Ball that rests when still, and no low health alarm. Inspired by
  [Metroid Zero Mission Redux](https://github.com/ShadowOne333/Metroid-Zero-Mission-Redux) by ShadowOne333; applied
  in memory, so your ROM file is never changed.
- **RetroAchievements**, optional. Cheats, mods and rewind are off in hardcore mode.
- **Import saves** from RetroArch, mGBA, VBA-M and others.
- **Desktop shortcut** that starts the game directly (Settings > Game > Shortcut).
- **Automatic updates** from this repository's releases, with your OK, without touching your saves.

## Saves

Saves, save states and settings live in your user folder, never inside the app:

- macOS: `~/Library/Application Support/MetroZero/MetroZero/`
- Windows: `%APPDATA%\MetroZero\MetroZero\`
- Linux: `~/.local/share/MetroZero/MetroZero/`

**Portable mode:** put an empty file named `portable.txt` next to MetroZero (next to the `.exe` on
Windows, the AppImage on Linux, or the app on macOS). MetroZero then keeps everything in a `userdata`
folder beside it, so the whole folder can live on a USB stick or a NAS. Copy your old files into
`userdata` to bring them along. A ROM or BIOS chosen from inside that folder is remembered relative to
it, so the folder keeps working when moved to another computer.

Settings > States > **Show save folder** opens it.

## Building from source

You need CMake 3.24 or newer and a C++20 compiler. SDL3, Dear ImGui and the other libraries are
downloaded during configure. On Linux, install SDL3's usual build packages first (the Linux job in
[build.yml](.github/workflows/build.yml) lists them).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/metrozero
```

## Contributing

Bug reports and pull requests are welcome. Keep game content out of the repository: no ROMs, BIOS
files, saves, save states, extracted assets or screenshots of the game.

## License

MetroZero's own code is [MIT](LICENSE). The downloadable builds also include the xBRZ smoothing
filter, which is GPL-3.0, so the builds as a whole are distributed under the GPL-3.0. Bundled
open-source components and fonts are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
