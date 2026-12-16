# Downwell — Amiga

An unofficial native Amiga port of **Downwell**, the 2015 action game by Moppin
(Ojiro Fumoto), published by Devolver Digital. Fall down a well, stomp and shoot
your way through its monsters with the gun boots, collect gems, and spend them in
the shops on the way down.

The port is written from the Windows Steam release's own program and data: its
GameMaker bytecode and resources were studied and reimplemented in C and C++ for
the Amiga, and the port is tested against them. It keeps the original's well,
art and palettes, and plays the sound effects on Paula.

Current Amiga release is **0.5 (16.12.2026)**, a vertical slice covering the
Caverns and the Catacombs.

## What to expect from 0.5

Play from the garden through all six levels (1-1 through 2-3) in normal or hard
mode. After the final Catacombs upgrade, the run ends at the Aquifer end-of-slice
screen. The release adds the Catacombs' enemies, traps and sound effects, and
loads each world's graphics as you enter it. The full change history is in the
[release ReadMe](release/ReadMe).

- Sound effects play on Paula. Music, worlds 3 onward and the PC version's
  Display, Language, Quick Start and key binding screens are outside this slice.
- Full speed on a PAL Amiga is 50 updates per second. Busy scenes and side rooms,
  especially in the Catacombs, can slow down on the target A1200. A faster
  processor helps.
- Both routes were tested on an emulated A1200 with 4 MB Fast RAM.

Please [report problems](https://github.com/Vesuri/downwell/issues) with what you
were doing when they happened.

## Requirements and installation

- Any Amiga with a 68020 or better, and Kickstart and Workbench 2.04 or newer.
  Its target machine, the one it is optimized and tested on, is an **A1200 with
  4 MB Fast RAM**.
- About 1 MB of free Chip memory and about 2.5 MB of further free memory (Fast or
  Chip). The game says so and does not start when it is not there.
- Installer 43 or newer and about 6 MB free on the hard disk for installation.
- Your own copy of **Downwell for Windows from Steam** (app 360740), version
  1.0.5. Copy its `Downwell` drawer (`Steam\steamapps\common\Downwell`) to the
  Amiga or to a medium the Amiga can read.

Download `Downwell-0.5.lha` from the
[latest release](https://github.com/Vesuri/downwell/releases/latest), extract it,
open its **Downwell Install** drawer and run **Install**. Choose the drawer the
`Downwell` drawer goes in, then select your Steam Downwell drawer. Every file is
checked, and other versions are refused. The installer converts the game's
graphics, rooms and sounds from your files into the port's own data files. Allow
about an hour or more on an A1200.

To update from 0.4, choose the same parent drawer and **Keep**, then select your
Steam Downwell drawer when prompted. The installer detects the missing Catacombs
files and regenerates the graphics and sound banks for 0.5. If the installer
offers to reuse a complete data drawer, choose **Replace** to regenerate it.
Your `save.ini` is preserved.

Start the installed **Downwell** icon, or `Downwell` from a Shell in its drawer.

No part of the original game is distributed: the archive holds only the port's
own files. See [the release ReadMe](release/ReadMe) for the full instructions.

## Controls

Joystick in port 2: left and right move, fire jumps and shoots (hold it to keep
shooting while you fall), and the second button cancels in the menus. On the
keyboard, A and D move, right Shift jumps and shoots, X cancels, Escape or P
pauses during play, and Escape quits elsewhere.

## Building

The Amiga build uses `m68k-amiga-elf-gcc`, `elf2hunk` and vasm, from AmigaXDev's
`make setup` (`~/.local/share/amiga/env.sh`). The tests and the data conversion
read your own Steam copy of the game, read-only, in `data/`; Git ignores it.

```sh
make extract           # the game's resources from data/, into extracted/ and generated/
make amiga             # the Amiga program: amiga/out/Downwell.exe
make release           # dist/Downwell-$(cat VERSION).lha, audited; clean tree only
make                   # the SDL host reference, then make run
```

How the port is built and tested is in the [development guide](docs/development.md),
the [release notes](docs/release.md) and the [project plan](PROJECT.md). Remaining
work is in [open-work.md](docs/open-work.md).

## Credits and licensing

Downwell and its original assets belong to Moppin and Devolver Digital. This is an
unofficial fan port, not affiliated with or endorsed by them. Amiga port by Vesa
Halttunen (Vesuri).

The installer's converter decodes the game's Ogg Vorbis sounds with Xiph.Org's
Tremor and libogg (BSD licences) and uses the AmigaXDev installer helpers
(LGPL-2.1-or-later); see [tools/install-data](tools/install-data). Those licences
apply to the converter only, not to the original game.
