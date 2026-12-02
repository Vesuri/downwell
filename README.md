# Downwell — Amiga

An unofficial native Amiga port of **Downwell**, the 2015 action game by Moppin
(Ojiro Fumoto), published by Devolver Digital. Fall down a well, stomp and shoot
your way through its monsters with the gun boots, collect gems, and spend them in
the shops on the way down.

The port is written from the Windows Steam release's own program and data: its
GameMaker bytecode and resources were studied and reimplemented in C and C++ for
the Amiga, and the port is tested against them. It keeps the original's well,
art and palettes, and plays the sound effects on Paula.

Current Amiga release: **0.3 (02.12.2026), an early alpha**.

## What to expect from 0.3

0.3 is the **world 1 slice**: the game from its start to the end of level 1-3,
with world 1's gameplay and visuals complete. It is for people who want to try
the port early and report what they find. Since 0.2 the pause menu is much
faster, the HUD and garden fade in without flicker, and the HUD stays on screen
through the jump into the well and the style select. The
[release ReadMe's History](release/ReadMe) lists every version's changes.

- **In this version:** the menus and the garden, the style select with all five
  styles, gameplay with the world's enemies, guns, combos and gem high, the shops,
  the side rooms with their time-stop, the upgrade choice between levels, death,
  results and Retry, hard mode, the pause menu with its palettes and options, and
  the saved game and records.
- **Not yet:** music; world 2 onwards. After level 1-3 the run ends at an
  end-of-slice screen.
- **Speed:** partly optimized. On the target machine gameplay averages about 30
  of its 50 updates a second: quiet stretches run at full speed, and the game
  slows down when the screen gets busy and in the side rooms. A faster processor
  helps. Full speed on a PAL Amiga is 50 updates a second, against the
  original's 60.
- **Testing:** on an emulated A1200 with 4 MB Fast RAM, and on a real A1200 with a
  68040 at 40 MHz ([video](https://www.youtube.com/watch?v=4q3sZ8uSJLg)).

Please [report problems](https://github.com/Vesuri/downwell/issues) with what you
were doing when they happened.

## Requirements and installation

- Any Amiga with a 68020 or better, and Kickstart and Workbench 2.04 or newer.
  Its target machine, the one it is optimized and tested on, is an **A1200 with
  4 MB Fast RAM**.
- About 1 MB of free Chip memory and about 2.5 MB of further free memory (Fast or
  Chip). The game says so and does not start when it is not there.
- Installer 43 or newer and about 4 MB free on the hard disk.
- Your own copy of **Downwell for Windows from Steam** (app 360740), version
  1.0.5. Copy its `Downwell` drawer (`Steam\steamapps\common\Downwell`) to the
  Amiga or to a medium the Amiga can read.

Download `Downwell-0.3.lha` from the
[latest release](https://github.com/Vesuri/downwell/releases/latest), extract it,
open its **Downwell Install** drawer and run **Install**. Choose the drawer the
`Downwell` drawer goes in, then select your Steam Downwell drawer. Every file is
checked, and other versions are refused. The installer converts the game's
graphics, rooms and sounds from your files into the port's own data files: about
an hour on an A1200, about eight minutes on a 50 MHz 68030.

To update, choose the same drawer and **Keep**. The converted data has not
changed since 0.2, so updating from 0.2 can use the existing data (the default)
and skip the conversion; from 0.1, choose Replace. The saved game is kept in
every case.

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
