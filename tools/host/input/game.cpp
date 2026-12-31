// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Do short presses of a gamepad and clicks of a mouse reach the game? The
// badge's side is badge.c, then port/bl_presses.cpp. The game's side is what
// NBlood's menu does with the buttons (CGameMenuMgr::Process() and Draw() in
// gamemenu.cpp, JOYSTICK_*() in joystick.cpp), once for each picture.

#include <stdio.h>

#include "bl_presses.cpp"

extern "C" {
void test_pad(uint32_t buttons, int ly);
void test_mouse(int dy, int buttons);
void test_pass(int ms);
void test_start(void);
}

int32_t           g_mouseBits;
void              (*g_mouseCallback)(int32_t, int32_t);
static int        click_state;
void              handleevents_updatemousestate(uint8_t down) { click_state = down ? MOUSE_PRESSED : MOUSE_RELEASED; }
static int32_t    axes[6];
controllerinput_t joystick = {axes, 0};

static bool in_play, in_menu = true;
extern "C" bool bl_game_in_play(void) { return in_play; }
extern "C" bool bl_game_in_menu(void) { return in_menu; }
extern "C" void bl_layer_gamepad(void) {}

static int64_t last_picture;
static char    did[400];
static void    note(char const* what) { strncat(did, what, sizeof(did) - strlen(did) - 1); }

// CGameMenuMgr::Process() for the gamepad: one button alone, and a change
static void process()
{
    static int32_t joyold;
    bl_menu_looks++;
    if (g_mouseBits & 1)
        note("L"), g_mouseBits &= ~1;
    bl_pad_looks++;
    int32_t const joy = joystick.bits;
    bl_pad_looks++;
    joystick.bits = 0;
    if (joy != joyold)
        switch (joy)
        {
            case 0: break;
            case 1 << BL_PAD_UP: note("U"); break;
            case 1 << BL_PAD_DOWN: note("D"); break;
            case 1 << BL_PAD_A: note("A"); break;
            case 1 << BL_PAD_B: note("B"); break;
            case 1 << BL_PAD_START: note("S"); break;
            default: note("?"); break;
        }
    joyold = joy;
}

// A picture of a menu that takes `ms`: the engine pumps twice, reads once.
static void menu(int pictures, int ms)
{
    for (int i = 0; i < pictures; i++)
    {
        bl_presses_pump(true, last_picture);
        process();
        if (click_state == MOUSE_RELEASED)
            note("c");  // an item under the pointer takes the click here
        if (click_state == MOUSE_PRESSED)
            click_state = MOUSE_HELD;
        else if (click_state == MOUSE_RELEASED)
            click_state = MOUSE_IDLE;
        test_pass(ms);
        last_picture = test_now();
    }
}

// A picture of play: what is down, a small letter when it goes up
static void play(int pictures, int ms)
{
    static int32_t before, mouse;
    for (int i = 0; i < pictures; i++)
    {
        bl_presses_pump(true, last_picture);
        int32_t const change = joystick.bits ^ before;
        before               = joystick.bits;
        if (change >> BL_PAD_A & 1)
            note(before >> BL_PAD_A & 1 ? "A" : "a");
        if (change >> BL_PAD_B & 1)
            note(before >> BL_PAD_B & 1 ? "B" : "b");
        if ((g_mouseBits ^ mouse) & 1)
            note(g_mouseBits & 1 ? "L" : "l");
        mouse = g_mouseBits;
        test_pass(ms);
        last_picture = test_now();
    }
}

static uint32_t const A = 1u << BL_PAD_A, B = 1u << BL_PAD_B, DOWN = 1u << BL_PAD_DOWN, UP = 1u << BL_PAD_UP;

static void tap(uint32_t button)
{
    test_pad(button, 128), test_pass(4);
    test_pad(0, 128), test_pass(4);
}
static void click()
{
    test_mouse(0, 1), test_pass(12);
    test_mouse(0, 0), test_pass(12);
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
    did[0] = 0;
}

int main()
{
    // The page before the game: A chose there, and is still down.
    test_pad(0, 128), test_mouse(0, 0);
    test_pad(A, 128);
    test_start();
    test_pass(50);
    menu(5, 20);
    test_pad(0, 128);
    menu(5, 20);
    check("A that is held from the page before the game", "");
    tap(A);
    menu(5, 20);
    check("the first press after it", "A");

    static int const slow[] = {5, 20, 60, 150, 400, 900};
    for (int ms : slow)
    {
        char what[80];
        tap(DOWN), tap(DOWN), tap(A);
        menu(12, ms);
        snprintf(what, sizeof(what), "down, down, A in one picture of %d ms", ms);
        check(what, "DDA");
        test_pad(DOWN, 128), test_pass(4), test_pad(A, 128), test_pass(4), test_pad(0, 128);
        menu(12, ms);
        snprintf(what, sizeof(what), "down rolls into A, %d ms", ms);
        check(what, "DA");
        test_pad(0, 0), test_pass(12), test_pad(0, 128), test_pass(12), test_pad(0, 255), test_pass(12), test_pad(0, 128);
        menu(12, ms);
        snprintf(what, sizeof(what), "the stick up and down, %d ms", ms);
        check(what, "UD");
        click(), click();
        menu(12, ms);
        snprintf(what, sizeof(what), "two clicks, %d ms", ms);
        check(what, "LcLc");
    }
    test_pad(UP, 128);
    menu(30, 20);
    test_pad(0, 128);
    menu(5, 20);
    check("a button that is held is one press", "U");

    // A level loads for five seconds after the menu: nobody asks, then play.
    in_menu = false;
    tap(A), click(), test_pass(5000), tap(B), test_pass(300);
    in_play = true;
    play(6, 16);
    check("presses while a level loads are not for the play", "");
    test_pad(A, 128), test_mouse(0, 1);
    play(5, 16);
    test_pad(0, 128), test_mouse(0, 0);
    play(5, 16);
    check("play: a press and a click", "ALal");
    tap(A), click(), test_pass(10);
    play(5, 16);
    check("play: shorter than a picture", "ALal");
    test_pad(A, 128);
    play(3, 16);
    test_pad(A | B, 128);
    play(3, 16);
    // Two pumps with no read: a film, or a wait for the clock, in play.
    bl_presses_pump(false, last_picture), test_pass(300), bl_presses_pump(false, last_picture);
    play(3, 16);
    test_pad(0, 128);
    play(3, 16);
    check("play: B while A is held", "ABab");
    test_pad(A, 128);
    play(3, 16);
    did[0]  = 0;
    in_play = false;
    in_menu = true;
    click_state = MOUSE_IDLE;  // the engine: m_mousecaught, until the next click
    menu(5, 20);
    test_pad(0, 128);
    menu(5, 20);
    check("A held from play into a menu", "");
    tap(A);
    menu(5, 20);
    check("and the press after it", "A");

    // A film begins: what was pressed before it does not end it.
    in_menu = false;
    tap(A), click();
    bl_presses_forget();
    bl_presses_pump(false, last_picture);
    checks++;
    if (joystick.bits != 0 || (g_mouseBits & 1) != 0)
        printf("FAILED a film: an old press\n"), failed++;
    tap(A);
    bl_presses_pump(false, last_picture);
    checks++;
    if (joystick.bits != (int32_t)A)
        printf("FAILED a film: a new press\n"), failed++;
    printf("presses: %d of %d right\n", checks - failed, checks);
    return failed != 0;
}
