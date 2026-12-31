// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The glue between main/ and the engine, and between the port's own files.

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BL_SD_MOUNT "/sd"
#define BL_FOLDER   "/blood"               // as the user sees it on the card
#define BL_GAME_DIR BL_SD_MOUNT BL_FOLDER  // data, settings, saves and log

/// Shows a message until a key goes down, then goes to the launcher.
typedef void (*bl_fatal_fn)(const char* message);

/// Start the engine on a task of its own with the episode file `ini`
/// (BLOOD.INI or CRYPTIC.INI). Returns at once.
void bl_tanmatsu_start(bl_fatal_fn fatal, const char* ini);

/// The engine cannot go on: show `message` and go to the launcher.
void bl_tanmatsu_fatal(const char* message) __attribute__((noreturn));

/// Stop the sound, the picture and USB, and go back to the launcher.
void bl_tanmatsu_quit(void) __attribute__((noreturn));

/// True once the power button asked the game to stop.
bool bl_tanmatsu_leaving(void);

/// The power button. The first press asks the game to stop; a second press,
/// or a game that does not stop in time, leaves at once.
void bl_tanmatsu_leave(void);

// bl_layer.cpp: the picture

/// Takes the internal RAM for the picture: before anything else can. The
/// second call does nothing.
void bl_video_reserve(void);
/// Wait for the last picture, at most half a second.
void bl_video_stop(void);
/// Show or hide the frame rate.
void bl_video_toggle_fps(void);

// bl_input.c: the badge's keys, a USB keyboard, mouse and gamepad

typedef enum {
    BL_BAR_NONE,   // an ordinary key
    BL_BAR_LEFT,   // the space bars: a key of their own in play, a space
    BL_BAR_RIGHT,  // in menus and text (bl_layer.cpp)
} bl_bar_t;

typedef struct {
    uint8_t code;  // the engine's scan code: PC set 1, with 0x80 for the extended keys
    uint8_t bar;   // bl_bar_t
    bool    down;
} bl_event_t;

// The buttons that the port names itself, by their number in SDL's order
enum {
    BL_PAD_A     = 0,
    BL_PAD_B     = 1,
    BL_PAD_START = 6,
    BL_PAD_UP    = 11,
    BL_PAD_DOWN  = 12,
};
// Behind SDL's 15 buttons: the left stick as a direction pad, up, down, left, right.
#define BL_PAD_STICK_UP 16

// How many of the changes that wait (bl_input.c)
typedef enum {
    BL_TAKE_NONE,
    BL_TAKE_NEXT,  // the next one: a menu, which sees one press at a time
    BL_TAKE_ALL,   // play: as it is now, and what was pressed on the way there
} bl_take_t;

typedef struct {
    int32_t  axis[6];   // SDL's order: left x, y, right x, y, left and right trigger; -32768 to 32767
    uint32_t buttons;   // SDL's order: A B X Y back guide start L3 R3 L1 R1 up down left right, then the stick
    uint32_t pressed;   // went down in the changes that were taken, also when up again
    bool     changed;   // there was a change to take
} bl_pad_t;

void bl_input_start(void);
// After the game has its memory: the USB host takes internal RAM.
void bl_input_start_usb(void);
// At once, for the page before the game (main.c). After bl_video_reserve().
void bl_input_start_usb_now(void);
void bl_input_stop(void);
/// A key event that no key sent (bl_autorun.cpp).
void bl_input_inject(uint8_t code, bool down);
/// The next key event, or false.
bool bl_input_poll(bl_event_t* event);
/// True once after events were lost: a key may miss its release.
bool bl_input_overflowed(void);
/// What the mouse moved since the last call.
bool bl_mouse_move(int* dx, int* dy);
/// Bits 0 left, 1 right, 2 middle, 3 and 4 the side buttons. `clicked`: went
/// down in the changes that were taken. False without a mouse.
bool bl_mouse_buttons(uint32_t* buttons, uint32_t* clicked, bl_take_t take);
/// Steps of the wheel since the last call, up is positive.
int bl_mouse_wheel(void);
/// False without a gamepad. One that was unplugged reads as let go.
bool bl_pad_poll(bl_pad_t* pad, bl_take_t take);
/// Forget the presses that wait. What is down stays down.
void bl_buttons_forget(void);
/// What is down on the gamepad, for the page before the game. Not while the
/// game runs. Call it every few ms.
uint32_t bl_pad_look(void);
/// A gamepad that is not there (bl_autorun.cpp).
void bl_pad_inject(uint32_t buttons);

// bl_game.cpp: what the layer asks the game

/// True while keys play the game: no menu, no text.
bool bl_game_in_play(void);
/// True while a menu is open.
bool bl_game_in_menu(void);
/// The line of the open menu that is chosen, for a test run. -1: no menu.
int bl_game_menu_line(void);
/// Ask the main loop to end.
void bl_game_quit(void);

// bl_presses.cpp: the buttons of the mouse and the gamepad

/// Hand what changed to the engine. `after_read`: the game read its input
/// since the last call. `last_picture`: when the last picture was drawn.
void bl_presses_pump(bool after_read, int64_t last_picture);
/// How often CGameMenuMgr::Process() looked for a press (../patches.cmake).
extern uint32_t bl_menu_looks;
/// A menu that did not look for so long is stuck in something else.
#define BL_UNSEEN_MENU_US 1000000
/// Forget the presses that the engine did not take yet.
void bl_presses_forget(void);
/// bl_layer.cpp: there is a gamepad.
void bl_layer_gamepad(void);

// bl_volume.c: the volume of the badge

/// In app_main(), with the card mounted: the volume that the player set in the
/// game, or else the launcher's.
void bl_volume_start(void);
/// A volume key: from here on it is the player's.
void bl_volume_step(int percent);
/// Headphones went in or out.
void bl_volume_jack(void);
/// Write the player's volume to the card, when it changed.
void bl_volume_save(void);

// bl_audio.cpp

void bl_audio_stop(void);
/// Microseconds in the mixer, music included, since the last call.
uint32_t bl_audio_take_us(void);

// bl_music.c: the CD tracks, streamed from the card

void bl_music_init(void);
/// Play an Ogg Vorbis file from the game's folder or from music/ in it, in
/// place of the one that plays. False, and no change, when it cannot.
bool bl_music_play(const char* name, bool loop);
void bl_music_stop(void);
/// 0 to 255.
void bl_music_volume(int volume);
/// Add the track to 16-bit stereo frames at the codec's rate: the audio task.
void bl_music_mix(int16_t* out, int frames);
/// Microseconds in the decoder and the card since the last call, what the
/// ring holds, and how often it ran empty since the start.
uint32_t bl_music_take_us(uint32_t* ready_ms, uint32_t* empty);

// bl_autorun.cpp: a test run with nobody at the badge, not in releases

/// Reads the script and starts its clock. False: there is none.
bool bl_autorun_read(void);
bool bl_autorun_active(void);
/// The script asks for Cryptic Passage.
bool bl_autorun_cryptic(void);
/// The script asks for the page that chooses the game, and uses it.
bool bl_autorun_pick(void);
/// The script asks for the USB host, which a test run does without.
bool bl_autorun_usb(void);
/// Options for the engine, up to a null pointer.
const char* const* bl_autorun_arguments(void);
/// The engine's picture: 8 bits a pixel, with an RGB565 palette.
void bl_autorun_picture(const uint8_t* pixels, int width, int height, const uint16_t* palette);

// bl_files.c

/// Before the engine opens its first file.
void bl_files_start(void);

/// Read statistics for the heartbeat: calls, bytes and microseconds since
/// the last call.
void bl_files_take_stats(uint32_t* reads, uint32_t* bytes, uint32_t* us);

#ifdef __cplusplus
}
#endif
