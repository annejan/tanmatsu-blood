// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-only
//
// What the platform layer asks the game (Blood's own headers).

#include "build.h"
#include "compat.h"
#include "common_game.h"
#include "blood.h"
#include "gamemenu.h"
#include "osd.h"

#include "bl_tanmatsu.h"

extern "C" bool bl_game_in_play(void) { return gInputMode == INPUT_MODE_0 && !(osd->flags & OSD_CAPTURE); }

extern "C" bool bl_game_in_menu(void) { return gGameMenuMgr.m_bActive && gGameMenuMgr.pActiveMenu != nullptr; }

extern "C" int bl_game_menu_line(void) { return bl_game_in_menu() ? gGameMenuMgr.pActiveMenu->m_nFocus : -1; }

// As Quit() in menu.cpp: the engine's quitevent only opens the menu.
extern "C" void bl_game_quit(void)
{
    gQuitGame = true;
    gGameMenuMgr.Deactivate();
}
