# tanmatsu-blood: working notes

## 1. The human's answers

- 2026-12-24: "/port-game Blood is installed via Steam". No other answers yet. Until they come, these defaults hold:
  - Data on the card in `/blood`, from the Steam release's `DOS/C/BLOOD`.
  - The base game and Cryptic Passage, with a choice at the start when both are there.
  - Modern-map extensions off, network play off.
- 2026-12-24: test on the badge without the human; the Amiga emulator and ink may leave AppFS (both done).
- 2026-12-24: prepare the public repository and everything else, so that the app repository's pull request can follow the human's test. The tag and the pull request wait for that test.
- 2026-12-24: the mix of licences (GPL-2.0-only, BUILD, Apache-2.0 of ESP-IDF) is not a problem for the release.

## 2. Decisions

| Subject | Decision | Why |
|---|---|---|
| Engine | NBlood af094bfa, unchanged submodule | A software renderer, demos in sync, one platform file (`sdlayer.cpp`). NotBlood is larger and its last work is older |
| Licence | The app is GPL-2.0-only with the BUILD licence | Blood's files say "version 2", with no "or later". No GPL-3 code can go in: not libADLMIDI, not the glue of the Duke3D and Shadow Warrior ports |
| Changes to upstream | Copies made at configure time, changed by `components/nblood/patches.cmake` | A submodule bump is then enough, and a text that moved stops the build |
| `NOONE_EXTENSIONS` | Off | 320 KB of code and 1.9 MB of memory. On a PC the demos ran the same with and without |
| MIDI | The DOSBox OPL emulator (`components/dbopl`) instead of Nuked OPL3 | Nuked takes 335 million instructions a second (simulated): a whole core |
| Mixer | 22050 Hz, each frame doubled for the codec; 32 voices | No sound of the game is above 22050 Hz |
| CD music | `port/bl_music.c` streams the Ogg files with stb_vorbis: a task on core 1 decodes ahead into a ring of 3 s in PSRAM. Off by default, as upstream (Options, Sound, Redbook audio); without the files the MIDI song plays | Upstream reads a whole file, up to 6.7 MB, into memory. Tested on a PC with `tools/host/music/run.sh` |
| Divisions | `port/bl_div.h` instead of libdivide's tables | 40 instructions a call instead of 362, about 800,000 a picture; same results |
| Map limits | 1024 sectors, 8192 walls, 4096 sprites, as in 1997 | All 69 maps fit; CP09 is the largest (986, 8002, 1200) |
| Video | 400x240 by default (twice as large on the panel), and 320x200, 640x384, 800x480 | The 8-bit frame of 96,000 bytes fits in internal RAM |
| Memory | Engine `.bss`, stack, heap: PSRAM. Tile cache 8 MB | smmalloc wanted 16 MB, the tile cache 96 MB, the sounds of a level 27.7 MB. The limits in `patches.cmake` bring `.bss` from 16 MB to 4.6 MB. They fix the format of saved games: do not change them after the first release |
| Sounds | Loaded when heard; the resource cache frees its oldest entries below 1.5 MB free | `gSoundRes.PrecacheSounds()` reads all of SOUNDS.RFF |
| Volume | The launcher's at the start (`port/bl_volume.c`). One set with the volume keys goes to `/sd/blood/volume.txt` and wins | 0.1.0 always started at 100 and saved none |
| Presses | One reader: the input task, 100 times a second, through the kit's `badge_hid_look()`. It keeps 16 changes. `port/bl_presses.cpp` hands them to the engine: in play at once, elsewhere the next one when the engine looked | The menu compares the gamepad with one button exactly, once a picture: two presses in one slow picture were both lost. It also throws away the keys behind the one that it takes. When the play begins after a menu or a load, taps that still wait are dropped (`forget_taps()` in `port/bl_layer.cpp`); a key that is held counts |
| Standstill | 60 s without progress, then a restart to the launcher and `/sd/blood/crash.txt` | Progress is each event pump, picture and file read. The music's own reads do not count |
| Input | The left space bar is Right Ctrl (fire), the right one X (second fire), the middle one Space | The engine's default keys fire with Right Ctrl only |
| Tasks | Game on core 0, priority 5; sound, picture and input on core 1 | As the other ports |

Benchmark: demos BLOOD000 to BLOOD003 (E1M1, E3M2, E6M1, E2M1) replay the same on every run on a PC. The player dies at step 3327, 1991, 3099 and 2797. A build that differs there has changed the game.

## 3. The badge

- Take it with `badge_claim` (tanmatsu MCP), `sd_folders` `/sd/blood` and `/sd/apps/com.annejan.blood`. Other sessions share it.
- Install over badgelink only. Never flash over serial.
- Log: `/sd/blood/blood-log.txt`; the run before it: `blood-log.old.txt`.

## 4. Builds

1. 2026-12-24, first boot, an unattended run of 2 minutes (412880c): first picture 4.8 s after the boot; menu, E1M1, walking, turning and shooting work; 52 to 53 fps at 400x240 in the level, 57.6 in a menu; mixer with MIDI 0.15 to 0.2 s a second of core 1; 14.8 MB of PSRAM and 115 KB of internal RAM free; the game's stack used 24 KB of 256. Crash at the quit: `fflush(NULL)`.

2. 2026-12-24, 0d6bd8d, unattended: clean quit; save 0.6 s and quick load 0.4 s as the longest picture; 52 to 60 fps in E1M1 (60 is the engine's limit).
3. Same build, the four demos in 4 minutes: no crash; mean 45.7 fps over 59 blocks of 4 s, lowest 30.1 (the graveyard of E1M1, 0:35 to 1:05); mixer at most 0.31 s a second; at least 10.7 MB of PSRAM free (an earlier version of this note said 13.3). No human has seen the panel or heard the speaker yet: the pictures are the engine's own, from the card, and the host's camera did not see the badge.
4. 2026-12-24, 2876751, the graveyard for 72 s: the 16-bit picture on both cores takes 1.85 ms instead of 2.67. The lowest block goes from 30.1 to 30.8 fps. Voxels (the gravestones) are 14% of the time.
5. 91311de, does not start: an illegal instruction before `app_main` (see the lesson on PSRAM code). The crash guard brought the launcher back.
6. dcd8786, the graveyard again: the 266 busiest functions run from PSRAM, and a demo no longer yields once a picture. Lowest block 36.4 fps, most of the graveyard 37 to 45, 60 in the lighter parts. Clean quit. The two changes were not measured apart.
7. dcd8786, the four demos in 4 minutes, as run 3: mean 54.2 fps instead of 45.7, lowest block 36.3 instead of 30.1; 10 of 59 blocks under 45 fps instead of 23. Mixer at most 0.32 s a second; at least 10.4 MB of PSRAM and 110 KB of internal RAM free. Clean quit. This build is also the copy in `/sd/apps/com.annejan.blood`.
8. 6ac253c, the graveyard with the CD music (Redbook audio on): the ring of 3 s never under 2.8 s, 11 to 12% of core 1 for the decoder and 6 to 11% for the mixer, against 20 to 32% for the mixer with MIDI. Frame rate as in run 6 (lowest 36.8).
9. Same build, Cryptic Passage by `-map CP01`: loads and plays, 57 to 60 fps. No music, because `-map` makes it a user map.
10. Same build, Cryptic Passage through the menu: its title art, episode and difficulty menus, CP01 with CD track 6; 2.3 s to load the level; 52 to 60 fps.
11. Same build at 800x480, demo 1: 12 to 24 fps. The picture is sharp, 9.8 ms of a frame is the conversion.
12. Same build at 320x200, demo 1: 43 to 60 fps.
13. The release build of 0.1.0's code from GitHub Actions (run 51632894673, commit of `main` before the tag; 1,554,336 bytes, 24 pages): starts, and draws 308 pictures in 5.2 s in the first demo (`numframes`, read over JTAG). Installed in AppFS and as the card copy, for the human's test. The panic path of the release build was not tried.

14. 2026-12-31, version 0.1.1 (port kit 0.4.0) on a PC. The release build of commit 0828850 is 1,562,080 bytes, 24 pages: 7,744 bytes more than 0.1.0; the repair of the keys after a load came after it. It uses 784 bytes more of internal RAM at the start (`_heap_start_high`), before the few bytes more for each task of `CONFIG_FREERTOS_USE_TRACE_FACILITY`. 190,848 bytes to spare for the DMA pool of 64 KB. `tools/host/input/run.sh`: 35 of 35 presses, 7 of 7 key sequences and 8 of 8 volumes right. `tools/host/music/run.sh`: no gap, no leak, no race, the largest difference with ffmpeg is 2. `tools/host/demotest.sh`: 292 of 12,000 pictures differ from upstream, as with 0.1.0.
15. 2026-12-31, version 0.1.1, test build of c5906ab, four scripts on the badge, no crash. "Volume 70, as in the launcher"; two quick taps of a simulated gamepad and of a key are two steps in the menu (in the main menu that is row 1 to row 4, because Multiplayer is switched off and skipped); new game, save, load, Quit by the menu; a save made by 0.1.0 loads; 70 s of pause and 70 s of open menu without a restart; Cryptic Passage chosen and begun by the simulated gamepad, menu on row 1 after it; a volume changed by the port is kept in `volume.txt`; a standstill made on purpose ends after 60 s in the launcher with a report in `crash.txt`. Internal RAM free in play: 111,067 bytes at least without USB, 104,571 with it. A tap up on the first save slot does not go to slot 10: the picture beside the list takes the focus and gives it to slot 1. That is NBlood's own way, so a script that wants slot 10 must go down nine times.

The game's own mix on a PC (upstream NBlood, the demos, 200 s, MIDI music, volumes of a first start): -11.2 LUFS, -13.5 dBFS on average, half of the seconds above -16.0 dBFS, and peaks at full scale. That is loud. At the launcher's 70 the badge plays it 26.8 dB softer than 0.1.0 did at 100 (0.8925 dB for each percent).

The films (16 files, 82 MB) went to the card in a card reader: 16 s to write, and every file read back the same. 
The human's playtest of build 13 with the films (2026-12-24): the logos play, "not fullscreen"; the start screen and the game start; the intro film has the full height; "Playing with mouse and keyboard is awesome", sound and picture all good. The logos are as in the original: the Monolith film has black bars of its own (320x144 of 320x200), and the GT film is 320x320, which the engine shows 1:1 in 640x480 as DOS Blood did.

Files of these runs: `build/runs/` (not in git).

Before that, not on the badge: the first build that links. 1666K, so 27 pages of AppFS, with 17 free. Install on the SD card (`make install-sd`): the launcher then makes the room itself.

`tools/host/demotest.sh` compares every picture of the demos between upstream and the patched files. Its steps were run by hand on 2026-12-24 (11,708 of 12,000 the same, the others differ in a few far voxel pixels). The whole script ran on 2026-12-31 with 0.1.1: again 292 pictures of 12,000 differ.

After the review's fixes, also on a PC (2026-12-24): the same pictures in the demos as before the fixes; the delirium view forced on, with AddressSanitizer in the renderer, overran `lookups` before the fix and not after it, at 400x240 and 320x200; save, load, save, load and 600 more ticks at four places in the demos, without a memory error. A saved game is 300 to 490 KB.

## Release 0.1.0

2026-12-24: tag `v0.1.0` (a2446db), CI run 51666829952, the binary's sha256 begins with 9687cbc7. It differs from the build that the human played in version, build time and checksums only (77 bytes), and was started once on the badge: it draws pictures. The app repository's pull request is https://github.com/Nicolai-Electronics/app-repository/pull/358 (merged and deployed the same day).

## Version 0.1.1

Prepared on 2026-12-31: port kit 0.4.0, the launcher's volume, short presses, the stall detector in the release build. CHANGELOG.md has the list. It ran on the badge by script (run 15 above).

## Lessons for the skill

- NBlood asks for 16 MB (smmalloc), 96 MB (tile cache) and 27.7 MB (sounds) at the start. Source: NBlood af094bfa `build/include/compat.h:1363`, `blood/src/tile.cpp:89`, `blood/src/blood.cpp:481`. Badge: no. Belongs: storage-memory.md.
- picolibc defines `CLOCK_MONOTONIC_RAW`, but ESP-IDF's `clock_gettime()` returns `EINVAL` for it: an engine that prefers it has a clock that never moves. Source: ESP-IDF v6.0.2 `components/esp_libc/src/time.c:265-288`. Badge: no. Belongs: symptoms.
- The Blood sources are GPL-2.0-only. Source: 171 file headers in `blood/src`. Badge: no. Belongs: choosing.md.
- CMake's `set(args ${ARGN})` drops empty arguments, so a patch list with an empty replacement shifts and can still match. Walk `ARGV${i}` by number. Source: this repository, `components/nblood/CMakeLists.txt` `nb_patch()`. Badge: no. Belongs: scaffold/patching.md (tanmatsu-homm2's `fh_patch` has the same code).
- libstdc++'s `new (std::nothrow)` calls the throwing `new`, which aborts under ESP-IDF without exceptions. Source: critic report, new_opnt.o disassembled. Badge: no. Belongs: storage-memory.md.
- Nuked OPL3 cannot run in real time next to a game: 335 million instructions a second against 27 to 41 for DOSBox's. Source: rv32 simulation of NBlood's opl3.cpp. Badge: no. Belongs: audio.md.
- The ESP32-P4's ROM has miniz functions, and the linker takes them before the ones in an engine: rename the engine's in a prefix header. Source: ESP-IDF v6.0.2 `esp32p4.rom.ld`. Badge: no. Belongs: scaffold/toolchain.md.
- A Build engine port below 400 lines needs larger `lookups` and mirror tables: off-screen views of 320x320 (Blood's delirium, Duke's tilt) set `ydim` to 320 without a new allocation. Source: AddressSanitizer on a PC, `components/nblood/patches.cmake`. Badge: no. Belongs: symptoms/4-crash-in-play.md or choosing.md.
- FatFs keeps a read error in the open file: retry in `--wrap=sdmmc_read_sectors`, below FatFs. Source: ESP-IDF `ff.c` ABORT, `port/bl_files.c`. Badge: no. Belongs: storage-memory.md.
- `pax_buf_init()` with no memory calls `free()` on the caller's `pax_buf_t`: give it your own pixels. Source: pax_gfx.c:121-125 (2.2.2). Badge: no. Belongs: tanmatsu conventions, display.
- tpk_profiler samples once a tick: at `CONFIG_FREERTOS_HZ=1000` that is 1000 Hz, so the file holds 6 s, the times in `profile_report.py` are ten times too long and the game is slowed. `tpk_profiler_stop()` also waits for ever when the sampler could not start. Fixed in tanmatsu-port-kit 0.4.0; the copy that this repository had is gone. Source: tpk_profiler.c:53,86,94 (cfabc18). Badge: no. Belongs: tanmatsu-port-kit; diagnostics.md.
- An app with a test script needs its clock before anything that waits for a key: a choice of games and an error screen both kept the badge. Source: `components/nblood/port/bl_autorun.cpp`, `main/main.c`. Badge: no. Belongs: tanmatsu unattended.md.
- `fflush(NULL)` crashes under ESP-IDF 6: picolibc's fflush() reads through the pointer (Load access fault, MTVAL 0x14). Build engines call it after writing the settings and before showing an error. `--wrap=fflush`. Source: `port/bl_files.c`; crash record of run 1. Badge: yes. Belongs: symptoms/3-crash-at-load.md or toolchain.md.
- Code that runs from PSRAM (`hot/`) must not hold anything that `--wrap`ped file calls use: ESP-IDF opens the console with `open()` before the first constructor, so before the copy. The app dies with an illegal instruction before `app_main`, and only the first second of the console shows it. `tools/hot_functions.py` leaves out `port/bl_files.c`. Source: `build/runs/early8.log`, dcd8786. Badge: yes. Belongs: scaffold/toolchain.md, "Hot code runs faster from PSRAM".
- The PSRAM code method in a Build engine: 273 KB, 266 functions, 30.8 to 36.4 fps in the slowest scene (one run each, together with one yield a picture less). Source: runs 4 and 6. Badge: yes. Belongs: scaffold/toolchain.md; symptoms/6-slow.md.
- A code range outside flash (PSRAM functions) is missing from tpk_profiler's backtraces and from tpk_crashlog's stall report: both keep only words from 0x40000000 to 0x44000000. The kit takes a range from the app for both since 0.4.0 (`tpk_profiler_code_range()`, `tpk_crashlog_code_range()`), and `CONFIG_TPK_CRASHLOG_STALL_PSRAM_CODE` is off here again: it also let pointers to `.bss` in. Source: review of 2026-12-24; run 7 against run 4 (the waits named the wrong function). Badge: yes for the profiler. Belongs: tanmatsu-port-kit; diagnostics.md.
- FatFs keeps a read error in the open file, so a stream must close and open its file again: a failed read ended a track for the whole level. Source: ESP-IDF `ff.c` ABORT and f_lseek; `tools/host/music/run.sh` with every 9th read failing. Badge: no. Belongs: audio.md; storage-memory.md.
- `badge_hid_get_state()` takes the changes away from `badge_hid_look()` since the port kit's 0.3.1: a port whose task looks and whose game thread also reads the mouse's movement must read that with `badge_hid_take_state(&st, false, false)`. Source: port-kit `badge_hid_host.c`; `port/bl_input.c`. Badge: no. Belongs: input.
- A menu that compares the gamepad's buttons with one button exactly (NBlood) loses both presses when two reach it in one picture. Hand out one change for each look, and count the looks in the engine's own read function. Source: `gamemenu.cpp` CGameMenuMgr::Process(), `port/bl_presses.cpp`. Badge: no. Belongs: symptoms, input.
- A button that chose on the page before the game is still down when the game starts: hide what is down at the start until it is let go. Source: `port/bl_input.c` first_look(). Badge: no. Belongs: input.
- A PC test that copies the patched files breaks when a later patch needs a new function of the port, and nobody sees it until it runs again: run every PC test before each release. Source: `tools/host/prepare.py`, broken by the CD music. Badge: no. Belongs: testing.
