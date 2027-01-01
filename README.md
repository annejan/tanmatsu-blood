# Blood for Tanmatsu

Blood (Monolith Productions, 1997) on the [Tanmatsu](https://tanmatsu.cloud)
badge, with [NBlood](https://github.com/NBlood/NBlood), a port of the game to
the EDuke32 version of the Build engine. NBlood is a git submodule and is not
changed: the port is a platform layer next to it and a short list of patches
that the build applies to copies.

Blood and the add-on Cryptic Passage run at 37 to 60 frames a second at
400x240, scaled to the whole screen. The slowest place so far is the graveyard
of the first level; most of the rest is above 50. It has music (MIDI or the
tracks of the CD), sound, the films, saved games and the demos.

Version 0.1.0 was tested on the badge: played by hand with a USB mouse and a
keyboard, with sound and the films, and scripted runs of the four demos, of a
new game in both games, and of saving and loading. Versions 0.1.1 and
0.1.2 are tested on a PC and by script on the badge, and not played by hand. Not tested: a real gamepad, and most of
the levels. Network play is not in this port. [CHANGELOG.md](CHANGELOG.md) has
the changes.

Install it from the app repository on the badge, or take the app from the
[releases](https://github.com/annejan/tanmatsu-blood/releases).

This repository and the app do not include game data. Bring your own copy.

## Game data

You need the MS-DOS files of Blood 1.21, for example "Blood: One Unit Whole
Blood" from Steam or GOG. Only the Steam release is tested. There they are in
`Blood/DOS/C/BLOOD`. Put them in the folder `/blood` on the SD card:

| Files | What for |
|---|---|
| `BLOOD.RFF`, `SOUNDS.RFF`, `GUI.RFF`, `BLOOD.INI`, `TILES000.ART` to `TILES017.ART`, `SURFACE.DAT`, `VOXEL.DAT` | The game (64 MB) |
| `CRYPTIC.INI`, `CP*.MAP`, `CPART07.AR_`, `CPART15.AR_` | Cryptic Passage |
| `BLOOD000.DEM` to `BLOOD003.DEM` | The demos behind the menu |
| `LOGO.SMK`, `GTI.SMK`, `CRYPTIC.SMK`, `CRYPTIC.WAV`, the folder `movie` | The films |
| `blood02.ogg` to `blood09.ogg` | The music of the CD. Turn it on in Options, Sound, Redbook audio. The MIDI music needs no files |

With the card in a card reader, `tools/copy-data.sh` copies them:

```
tools/copy-data.sh --movies --music <the DOS files> <the card>/blood
```

Saved games and settings go to the same folder. With the files of Cryptic
Passage on the card, the app asks at the start which game to play.

After a crash, or when the game stood still for a minute, the badge goes back to
the launcher, and `/blood/crash.txt` has a report.

## Controls

| Key | What it does |
|---|---|
| W, A, S, D, or the arrow keys | Walk and turn |
| Left space bar | Fire |
| Right space bar, or X | Second way to fire |
| Middle space bar | Jump |
| E | Open, use |
| Ctrl | Crouch |
| Shift | Run |
| 1 to 0 | Weapons |
| F1 to F6, Esc, Enter, Tab | As in the game |
| Fn + F1 to F6 | F7 to F12: Fn + F3 is quick load, Fn + F4 quits |
| Fn + Up, Down | Look up and down |
| Fn + Left, Right | Aim up and down |
| Fn + Enter | Look straight ahead |
| Fn + C | Always run |
| Fn + F | Frame rate |
| Volume keys | The volume. The game starts at the launcher's; when you change it here, the game keeps yours |
| Power button | Leave the game |

A USB mouse or keyboard on the USB-A port works too. A gamepad should work, but
no real one was tried: Start opens the menu, and there the cross or the left
stick choose, A is Enter and B goes back.

## Build

You need ESP-IDF v6.0.2. Put its path in the file `.IDF_PATH`.

```
git submodule update --init
make build                 # debug: log on the SD card
make build RELEASE=1       # release
make install               # to the badge, over badgelink
make run
```

The app goes on the badge over badgelink only. Do not flash a Tanmatsu over
its serial port.

## How it works

- `components/nblood/NBlood`: the engine and the game, unchanged.
- `components/nblood/patches.cmake`: the changes, made to copies in the build
  folder.
- `components/nblood/stb`: stb_vorbis, the decoder for the CD music, unchanged
  (MIT or public domain).
- `components/nblood/port`: video, input, sound, files, memory and the game
  task.
- `port-kit`: [tanmatsu-port-kit](https://github.com/annejan/tanmatsu-port-kit),
  for the display, the audio task, USB input, the SD log and the crash
  record.
- The game draws 8-bit pictures of 400x240. The port converts them to RGB565
  through the palette on both cores, and the PPA scales them to the panel.
  Options, Display, Video mode has other sizes: 320x200 is faster, and 800x480 is sharp but
  runs at 12 to 24 frames a second.
- `components/nblood/hot`: the 266 busiest functions run from PSRAM instead of
  flash. With one other change, the slowest scene went from 31 to 36 frames a
  second.
- `components/nblood/port/bl_music.c` streams the CD tracks: a task decodes
  three seconds ahead, so the card never holds up the sound.
- `tools/host`: tests for a PC. `NOTES.md` has the decisions and measurements.

## Licence

- The Build engine is copyright (c) 1993-1997 Ken Silverman, under his BUILD
  licence. It permits distribution free of charge only: no commercial use.
- The game code of NBlood is under the GNU General Public License, version 2.

| Part | Licence |
|---|---|
| Build engine (`source/build` in the NBlood submodule) | BUILD licence (`LICENSES/LicenseRef-BUILD.txt`) |
| Blood (`source/blood`) | GPL-2.0-only |
| Sound and control libraries (`source/audiolib`, `source/mact`) | GPL-2.0-or-later |
| Smacker decoder (`source/libsmackerdec`) | LGPL-2.1-or-later |
| Tanmatsu port (`main/`, `components/nblood/`) | GPL-2.0-or-later; `port/bl_game.cpp` GPL-2.0-only |
| DOSBox's OPL emulator (`components/dbopl`) | GPL-2.0-or-later, two headers LGPL-2.1-or-later |
| stb_vorbis (`components/nblood/stb`) | MIT or public domain |
| tanmatsu-port-kit (`port-kit`) | MIT and BSD-2-Clause, one file Unlicense or CC0-1.0 |
| Build files from tanmatsu-template | CC0-1.0 |

[LICENSE](LICENSE) names the authors and the libraries in the app, and
`LICENSES/` has the texts. `tools/reuse-check.sh` checks this repository
against the [REUSE](https://reuse.software/) specification.

Blood is a trademark of its owner. This project is not affiliated with or
endorsed by the owners of Blood, Monolith Productions, Ken Silverman or the
NBlood developers.
