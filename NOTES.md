# tanmatsu-blood: working notes

## 1. The human's answers

- 2026-12-24: "/port-game Blood is installed via Steam". No other answers yet. Until they come, these defaults hold:
  - Data on the card in `/blood`, from the Steam release's `DOS/C/BLOOD`.
  - The base game and Cryptic Passage, with a choice at the start when both are there.
  - Modern-map extensions off, network play off.

## 2. Decisions

| Subject | Decision | Why |
|---|---|---|
| Engine | NBlood af094bfa, unchanged submodule | A software renderer, demos in sync, one platform file (`sdlayer.cpp`). NotBlood is larger and its last work is older |
| Licence | The app is GPL-2.0-only with the BUILD licence | Blood's files say "version 2", with no "or later". No GPL-3 code can go in: not libADLMIDI, not the glue of the Duke3D and Shadow Warrior ports |
| Changes to upstream | Copies made at configure time, changed by `components/nblood/patches.cmake` | A submodule bump is then enough, and a text that moved stops the build |
| `NOONE_EXTENSIONS` | Off | 320 KB of code and 1.9 MB of memory. On a PC the demos ran the same with and without |
| Map limits | 1024 sectors, 8192 walls, 4096 sprites, as in 1997 | All 69 maps fit; CP09 is the largest (986, 8002, 1200) |
| Video | 400x240 by default (twice as large on the panel), and 320x200, 640x384, 800x480 | The 8-bit frame of 96,000 bytes fits in internal RAM |
| Memory | Engine `.bss`, stack, heap: PSRAM. Tile cache 8 MB | smmalloc wanted 16 MB, the tile cache 96 MB, the sounds of a level 27.7 MB |
| Sounds | Loaded when heard; the resource cache frees its oldest entries below 1.5 MB free | `gSoundRes.PrecacheSounds()` reads all of SOUNDS.RFF |
| Input | The left space bar is Right Ctrl (fire), the right one X (second fire), the middle one Space | The engine's default keys fire with Right Ctrl only |
| Tasks | Game on core 0, priority 5; sound, picture and input on core 1 | As the other ports |

Benchmark: demos BLOOD000 to BLOOD003 (E1M1, E3M2, E6M1, E2M1) replay the same on every run on a PC. The player dies at step 3327, 1991, 3099 and 2797. A build that differs there has changed the game.

## 3. The badge

- Take it with `badge_claim` (tanmatsu MCP), `sd_folders` `/sd/blood` and `/sd/apps/com.annejan.blood`. Other sessions share it.
- Install over badgelink only. Never flash over serial.
- Log: `/sd/blood/blood-log.txt`; the run before it: `blood-log-old.txt`.

## 4. Builds

None on the badge yet.

## Lessons for the skill

- NBlood asks for 16 MB (smmalloc), 96 MB (tile cache) and 27.7 MB (sounds) at the start. Source: NBlood af094bfa `build/include/compat.h:1363`, `blood/src/tile.cpp:89`, `blood/src/blood.cpp:481`. Badge: no. Belongs: storage-memory.md.
- picolibc defines `CLOCK_MONOTONIC_RAW`, but ESP-IDF's `clock_gettime()` returns `EINVAL` for it: an engine that prefers it has a clock that never moves. Source: ESP-IDF v6.0.2 `components/esp_libc/src/time.c:265-288`. Badge: no. Belongs: symptoms.
- The Blood sources are GPL-2.0-only. Source: 171 file headers in `blood/src`. Badge: no. Belongs: choosing.md.
