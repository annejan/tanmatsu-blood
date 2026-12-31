// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Which key presses reach the game? run.sh cuts hand_out_events() and what is
// around it out of port/bl_layer.cpp, as keys.inc. The engine's side is a menu
// that takes one key for each picture, a level load, and play.

#include <deque>
#include <stdio.h>
#include <string.h>

#include "bl_tanmatsu.h"

#define NUMKEYS 256
#define ESP_LOGW(...) ((void)0)
static char const TAG[] = "";

static int64_t now_us = 1000000;
static int64_t esp_timer_get_time(void) { return now_us; }

static std::deque<bl_event_t> queue;
extern "C" bool bl_input_poll(bl_event_t* ev)
{
    if (queue.empty())
        return false;
    *ev = queue.front();
    queue.pop_front();
    return true;
}
extern "C" bool bl_input_overflowed(void) { return false; }

static bool in_play, in_menu;
extern "C" bool bl_game_in_play(void) { return in_play; }
extern "C" bool bl_game_in_menu(void) { return in_menu; }
uint32_t bl_menu_looks;
extern "C" void bl_presses_pump(bool, int64_t) {}
extern "C" void bl_presses_forget(void) {}

static char    did[200];
static bool    down[NUMKEYS];
static char    first;  // the key that the menu sees when it looks
static int64_t last_present;
static uint8_t repeat_code;
static int64_t repeat_at;
static void    release_all(void) {}
static void    key(uint8_t, bool, bool) {}
static void    handle_event(bl_event_t const& ev)
{
    down[ev.code] = ev.down;
    if (ev.down && !first)
        first = (char)ev.code;
}

#include "keys.inc"

static void note(char c) { did[strlen(did)] = c; }

static void press(char c) { queue.push_back({(uint8_t)c, 0, true}); }
static void let_go(char c) { queue.push_back({(uint8_t)c, 0, false}); }
static void tap(char c) { press(c), let_go(c); }

static void menu(int pictures)
{
    for (int i = 0; i < pictures; i++, now_us += 20000)
    {
        first = 0;
        hand_out_events(true);
        bl_menu_looks++;
        if (first)
            note(first);
    }
}

// PreloadCache() pumps the events, and nobody reads the keys.
static void load(int ms)
{
    for (int i = 0; i < ms; i += 20, now_us += 20000)
        hand_out_events(false);
}

// A capital when a key is down in a picture, a small letter when it is up again
static void play(int pictures)
{
    static bool before[NUMKEYS];
    for (int i = 0; i < pictures; i++, now_us += 20000)
    {
        hand_out_events(true);
        for (int c = 'A'; c <= 'Z'; c++)
        {
            if (down[c] != before[c])
                note(down[c] ? (char)c : (char)(c + 32));
            before[c] = down[c];
        }
    }
}

static int checks, failed;
static void check(char const* what, char const* want)
{
    checks++;
    if (strcmp(did, want) != 0)
    {
        printf("FAILED %s: \"%s\", not \"%s\"\n", what, did, want);
        failed++;
    }
    memset(did, 0, sizeof(did));
}

int main(void)
{
    in_menu = true;
    tap('D'), tap('D'), tap('E');
    menu(10);
    check("three quick keys in a menu", "DDE");

    // LoadGame() in menu.cpp: the menu is open until the level is there.
    tap('E'), tap('E'), tap('E');
    menu(1);
    load(600);
    in_menu = false, in_play = true;
    play(8);
    check("Enter three times at a saved game", "E");
    // SaveGame() does not pump at all.
    in_play = false, in_menu = true;
    menu(2);
    tap('E'), tap('E');
    menu(1);
    in_menu = false, in_play = true;
    play(8);
    check("Enter twice at a game to save", "E");
    in_play = false, in_menu = true;
    tap('E');
    menu(1);
    load(3000);
    tap('E'), tap('F');
    in_menu = false, in_play = true;
    play(8);
    check("keys at the end of a load", "E");

    in_play = false, in_menu = true;
    tap('E');
    menu(1);
    load(600);
    press('W');
    in_menu = false, in_play = true;
    play(8);
    let_go('W');
    play(8);
    check("a key that is held into the play", "EWw");

    press('W');
    play(2);
    in_play = false, in_menu = true;
    menu(2);
    let_go('W'), press('W');
    in_menu = false, in_play = true;
    play(4);
    let_go('W');
    play(4);
    did[strcspn(did, "w")] = 0;
    check("held, and held again when the menu closes", "W");

    memset(did, 0, sizeof(did));
    tap('F'), tap('F');
    play(12);
    check("play: two quick taps", "FfFf");
    printf("keys: %d of %d right\n", checks - failed, checks);
    return failed != 0;
}
