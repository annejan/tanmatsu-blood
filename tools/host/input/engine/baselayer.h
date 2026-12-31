// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What port/bl_presses.cpp uses of the engine's baselayer.h, for game.cpp.
#pragma once
#include <stdint.h>
#include <string.h>

enum { MOUSE_IDLE, MOUSE_PRESSED, MOUSE_HELD, MOUSE_RELEASED };

extern int32_t g_mouseBits;
extern void (*g_mouseCallback)(int32_t, int32_t);
void handleevents_updatemousestate(uint8_t state);

struct controllerinput_t
{
    int32_t* pAxis;
    int32_t  bits;
};
extern controllerinput_t joystick;
