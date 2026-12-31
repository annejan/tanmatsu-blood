// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The buttons of the mouse and the gamepad, from bl_input.c to the engine's
// own variables: all at once in play, one by one in menus. A PC test is in
// ../../../tools/host/input.

#include "baselayer.h"
#include "build.h"
#include "bl_tanmatsu.h"
#include "esp_timer.h"

void handleevents_updatemousestate(uint8_t state);  // bl_layer.cpp

// The mouse. Bits are set and cleared once for each press and release, never
// from the level: the menus clear a bit to say that they used the press.

static int const mouse_bit[5] = {0, 1, 2, 3, 6};  // left, right, middle, the two at the side

static void mouse_button(int b, bool down)
{
    int const bit = 1 << mouse_bit[b];
    if (down)
        g_mouseBits |= bit;
    else
        g_mouseBits &= ~bit;
    if (b == 0)
        handleevents_updatemousestate(down);
    if (g_mouseCallback)
        g_mouseCallback(b < 3 ? b + 1 : b + 4, down);
}

// Presses, and who looks at them
//
// In play every call gets all that changed since the last one: a shot must not
// come late. A menu, a film or a "press a key" page looks once for each picture
// or less, and takes only one press when it looks. So there the changes are
// handed out one by one, the next one when the last one was seen. The engine
// says so here (../patches.cmake).

extern "C" {
uint32_t bl_menu_looks;  // CGameMenuMgr::Process()
uint32_t bl_pad_looks;   // JOYSTICK_GetControllerButtons() and JOYSTICK_ClearAllButtons()
}

// Nobody looks: a level loads, or a page that takes no presses. In a menu
// somebody always does, but its picture can take long.
#define UNSEEN_US 250000
#define LOAD_US   1000000  // no frame of play for so long: a level loaded

static bool     playing;    // the last call was in play
static bool     left_play;  // a call was not, since play
static int64_t  last_play;
static uint32_t pad_before, mouse_before;  // what the engine was told is down

static bool unseen_too_long(int64_t since, int64_t now)
{
    return now - since > (bl_game_in_menu() ? BL_UNSEEN_MENU_US : UNSEEN_US);
}

static void mouse_buttons(int64_t last_picture)
{
    static int64_t  given_at, given_picture;
    static uint32_t given_look;
    int64_t const   now = esp_timer_get_time();
    // The menus read the mouse in Process() and in Draw().
    bool const  seen = last_picture != given_picture && (!bl_game_in_menu() || bl_menu_looks != given_look);
    uint32_t    down, clicked;
    if (!bl_mouse_buttons(&down, &clicked, playing ? BL_TAKE_ALL : seen || unseen_too_long(given_at, now) ? BL_TAKE_NEXT : BL_TAKE_NONE))
        return;
    // A click shorter than a frame: down now, up at the next call.
    uint32_t const state = playing ? down | (clicked & ~mouse_before) : down;
    if (state != mouse_before)
    {
        given_at      = now;
        given_picture = last_picture;
        given_look    = bl_menu_looks;
    }
    for (int b = 0; b < 5; b++)
        if ((state ^ mouse_before) >> b & 1)
            mouse_button(b, state >> b & 1);
    mouse_before    = state;
    int const wheel = bl_mouse_wheel();
    if (wheel != 0)
    {
        g_mouseBits |= wheel > 0 ? 16 : 32;
        if (g_mouseCallback)
            g_mouseCallback(wheel > 0 ? 5 : 6, 1);
    }
}

#define PAD_BUTTONS 0x7fffu

static void pad_buttons(void)
{
    static int64_t  given_at;
    static uint32_t given_look;
    int64_t const   now  = esp_timer_get_time();
    bool const      next = bl_pad_looks != given_look || unseen_too_long(given_at, now);
    bl_pad_t        pad;
    if (!bl_pad_poll(&pad, playing ? BL_TAKE_ALL : next ? BL_TAKE_NEXT : BL_TAKE_NONE))
        return;
    bl_layer_gamepad();
    if (joystick.pAxis == nullptr)
        return;
    memcpy(joystick.pAxis, pad.axis, sizeof(pad.axis));

    if (playing)
    {
        uint32_t const state = pad.buttons | (pad.pressed & ~pad_before);
        joystick.bits        = (joystick.bits & state & PAD_BUTTONS) | (state & ~pad_before & PAD_BUTTONS);
        pad_before           = state;
    }
    else
    {
        if (pad.changed)
        {
            // A menu wants the press alone, and the left stick as a direction
            // pad. A wait in play, such as a film, keeps what is held.
            if (bl_game_in_play())
                joystick.bits &= pad.buttons;
            else
                joystick.bits = (pad.pressed >> BL_PAD_STICK_UP & 15) << BL_PAD_UP;
            joystick.bits |= pad.pressed & PAD_BUTTONS;
            given_at   = now;
            given_look = bl_pad_looks;
        }
        pad_before = pad.buttons;
    }
}

// Which of the two it is now. A press in a menu or while a level loads is not
// for the play after it.
static void look_for_play(bool after_read)
{
    int64_t const now = esp_timer_get_time();
    playing           = after_read && bl_game_in_play();
    // What is held when a menu opens is no press in it.
    static bool in_menu;
    if (bl_game_in_menu() && !in_menu)
        joystick.bits = 0;
    in_menu = bl_game_in_menu();
    if (!playing)
    {
        left_play |= !bl_game_in_play() || now - last_play > LOAD_US;
        return;
    }
    if (left_play)
    {
        left_play = false;
        bl_presses_forget();
    }
    last_play = now;
}

extern "C" void bl_presses_pump(bool after_read, int64_t last_picture)
{
    look_for_play(after_read);
    mouse_buttons(last_picture);
    pad_buttons();
}

// What is down stays down, but it is no new press.
extern "C" void bl_presses_forget(void)
{
    bl_buttons_forget();
    joystick.bits = 0;
    bl_pad_t pad;
    if (bl_pad_poll(&pad, BL_TAKE_NONE))
        pad_before = pad.buttons;
    uint32_t down, clicked;
    if (!bl_mouse_buttons(&down, &clicked, BL_TAKE_NONE))
        return;
    for (int b = 0; b < 5; b++)
        if ((mouse_before & ~down) >> b & 1)
            mouse_button(b, false);
    mouse_before = down;
}
