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

/// Wait for the last picture, at most half a second.
// Takes the internal RAM for the picture: before anything else can.
void bl_video_reserve(void);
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

typedef struct {
    int32_t  axis[6];   // SDL's order: left x, y, right x, y, left and right trigger; -32768 to 32767
    uint32_t buttons;   // SDL's order: A B X Y back guide start L3 R3 L1 R1 up down left right
    uint32_t pressed;   // went down since the last call, also when up again
} bl_pad_t;

void bl_input_start(void);
// After the game has its memory: the USB host takes internal RAM.
void bl_input_start_usb(void);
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
/// down since the last call. `wheel`: steps, up is positive.
bool bl_mouse_buttons(uint8_t* buttons, uint8_t* clicked, int* wheel);
/// False without a gamepad. One that was unplugged reads as let go.
bool bl_pad_poll(bl_pad_t* pad);

// bl_game.cpp: what the layer asks the game

/// True while keys play the game: no menu, no text.
bool bl_game_in_play(void);
/// Ask the main loop to end.
void bl_game_quit(void);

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
