# Blood for Tanmatsu

Blood (Monolith Productions, 1997) on the [Tanmatsu](https://tanmatsu.cloud)
badge, with [NBlood](https://github.com/NBlood/NBlood), a port of the game to
the EDuke32 version of the Build engine. NBlood is a git submodule and is not
changed: the port is a platform layer next to it and a short list of patches
that the build applies to copies.

**Not playable yet: this is work in progress.**

Bring your own copy of the game. This repository and the app have no game
data.

## Game data

You need the MS-DOS files of Blood 1.21, for example "Blood: One Unit Whole
Blood" from Steam or GOG. In the Steam release they are in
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

Saved games and settings go to the same folder.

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
| Volume keys | Speaker volume |
| Power button | Leave the game |

A USB mouse, keyboard or gamepad on the USB-A port works too.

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
  through the palette, and the PPA scales them to the panel.

## Licence

GPL-2.0-only for the game and the BUILD licence for the engine. See
`LICENSE` for the parts.
