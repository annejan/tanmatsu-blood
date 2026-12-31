// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Keys, a USB mouse and a USB gamepad for the engine (bl_layer.cpp).
//
// The BSP's queue holds 32 events, and one key press is up to three. A
// level load would lose some, and a lost release is a key that stays down.
// A task moves them into a larger queue.
//
// The same task reads the gamepad and the mouse's buttons, 100 times a second,
// and keeps every change until the game takes it: a press that begins and ends
// while the game draws or loads is not lost.
//
// The badge has no F7 to F12, Page Up and Down, Home, End, Delete, Insert,
// Pause, Caps Lock and Scroll Lock: Fn with another key sends them.

#include <string.h>

#include "badge_hid_host.h"
#include "bl_tanmatsu.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char TAG[] = "input";

#define QUEUE_LENGTH 256

static QueueHandle_t bsp_queue, events;
static TaskHandle_t  drain_task;
static bool          usb_wanted;  // the USB host runs, or starts in a moment
static volatile bool stopping;
static volatile bool overflowed;

// Engine scan codes that the badge's keys send with Fn.
static const struct {
    uint8_t key, with_fn;
} fn_keys[] = {
    {0x3b, 0x41},  // F1: F7, the view from behind
    {0x3c, 0x42},  // F2: F8, the display menu
    {0x3d, 0x43},  // F3: F9, quick load
    {0x3e, 0x44},  // F4: F10, quit
    {0x3f, 0x57},  // F5: F11
    {0x40, 0x58},  // F6: F12, a screenshot
    {0xc8, 0xc9},  // Up: Page Up, look up
    {0xd0, 0xd1},  // Down: Page Down, look down
    {0xcb, 0xc7},  // Left: Home, aim up
    {0xcd, 0xcf},  // Right: End, aim down
    {0x1c, 0x4c},  // Enter: keypad 5, centre the view
    {0x0e, 0xd3},  // Backspace: Delete
    {0x0f, 0xd2},  // Tab: Insert
    {0x19, 0x59},  // P: Pause
    {0x2e, 0x3a},  // C: Caps Lock, always run
    {0x23, 0x46},  // H: Scroll Lock, put the weapon away
};

#define KEY_F     0x21
#define KEY_FN    0x55
#define KEY_SPACE 0x39

// The codes that the left and right space bars play as: Right Ctrl (fire)
// and X (the other way to fire) in the engine's default keys.
#define KEY_LEFT_BAR  0x9d
#define KEY_RIGHT_BAR 0x2d

static bool    fn_held;
static uint8_t sent[256];  // what a key sent when it went down

static void send(uint8_t code, bool down, bl_bar_t bar)
{
    const bl_event_t ev = {.code = code, .bar = (uint8_t)bar, .down = down};
    if (xQueueSend(events, &ev, 0) != pdTRUE) {
        overflowed = true;
    }
}

// A BSP scan code as the engine counts them. 0: not for the engine.
static uint8_t engine_code(uint32_t sc)
{
    if ((sc & 0xff00) == 0xe000) {
        switch (sc) {
            case BSP_INPUT_SCANCODE_ESCAPED_KPMINUS:  // the BSP's name for the keypad's slash
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_KPSLASH:
                return 0xb5;
            case BSP_INPUT_SCANCODE_ESCAPED_KPENTER:
            case BSP_INPUT_SCANCODE_ESCAPED_RCTRL:
            case BSP_INPUT_SCANCODE_ESCAPED_RALT:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_HOME:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_UP:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_PGUP:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_LEFT:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_RIGHT:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_END:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_PGDN:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_INSERT:
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_DEL:
                return (uint8_t)((sc & 0x7f) | 0x80);
            default:
                return 0;
        }
    }
    return sc < 0x59 ? (uint8_t)sc : 0;
}

static void handle_scancode(uint32_t raw)
{
    const bool    down = (raw & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0;
    const uint8_t code = engine_code(raw & ~(uint32_t)BSP_INPUT_SCANCODE_RELEASE_MODIFIER);
    if (code == KEY_FN) {
        fn_held = down;
        return;
    }
    // The three space bars share one scan code: handle_navigation().
    if (code == 0 || code == KEY_SPACE) {
        return;
    }
    if (!down) {
        if (sent[code] != 0) {
            send(sent[code], false, BL_BAR_NONE);
            sent[code] = 0;
        }
        return;
    }
    uint8_t out = code;
    if (fn_held) {
        if (code == KEY_F) {
            bl_video_toggle_fps();
            return;
        }
        for (size_t i = 0; i < sizeof(fn_keys) / sizeof(fn_keys[0]); i++) {
            if (fn_keys[i].key == code) {
                out = fn_keys[i].with_fn;
                break;
            }
        }
    }
    if (sent[code] != 0 && sent[code] != out) {
        send(sent[code], false, BL_BAR_NONE);
    }
    sent[code] = out;
    send(out, true, BL_BAR_NONE);
}

static void handle_navigation(const bsp_input_event_args_navigation_t* nav)
{
    switch (nav->key) {
        case BSP_INPUT_NAVIGATION_KEY_SPACE_L:
            send(KEY_LEFT_BAR, nav->state, BL_BAR_LEFT);
            break;
        case BSP_INPUT_NAVIGATION_KEY_SPACE_M:
            send(KEY_SPACE, nav->state, BL_BAR_NONE);
            break;
        case BSP_INPUT_NAVIGATION_KEY_SPACE_R:
            send(KEY_RIGHT_BAR, nav->state, BL_BAR_RIGHT);
            break;
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
            if (nav->state) {
                bl_volume_step(5);
            }
            break;
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
            if (nav->state) {
                bl_volume_step(-5);
            }
            break;
        default:
            break;
    }
}

// The buttons of a gamepad or a mouse: each change waits here until the game
// takes it.

#define CHANGES 16

typedef struct {
    uint32_t newest;  // what is down now
    uint32_t given;   // what the game was told
    uint32_t hidden;  // down since before the game looked: not a press, until it is let go
    uint32_t wait[CHANGES];
    int      first, count;
} changes_t;

static portMUX_TYPE  lock = portMUX_INITIALIZER_UNLOCKED;
static volatile bool pad_seen, mouse_seen;
static changes_t     pad_changes, mouse_changes;
static int32_t       pad_axis[6];

static void changes_add(changes_t* c, uint32_t down)
{
    c->hidden &= down;
    down &= ~c->hidden;
    if (down == c->newest) {
        return;
    }
    c->newest = down;
    // Full: the last place gets the newest, so in the end the game knows what is down.
    const int at                    = c->count < CHANGES ? c->count++ : CHANGES - 1;
    c->wait[(c->first + at) % CHANGES] = down;
}

static bool changes_take(changes_t* c, bl_take_t take, uint32_t* down, uint32_t* pressed)
{
    const bool some = take != BL_TAKE_NONE && c->count > 0;
    *pressed        = 0;
    while (take != BL_TAKE_NONE && c->count > 0) {
        const uint32_t next = c->wait[c->first];
        c->first            = (c->first + 1) % CHANGES;
        c->count--;
        *pressed |= next & ~c->given;
        c->given = next;
        if (take == BL_TAKE_NEXT) {
            break;
        }
    }
    *down = c->given;
    return some;
}

static void changes_forget(changes_t* c)
{
    c->count = 0;
    c->given = c->newest;
}

// The gamepad. In a test build the script has one too (bl_autorun.cpp).

#ifndef BLOOD_RELEASE
static volatile bool     script_pad;
static volatile uint32_t script_buttons;

void bl_pad_inject(uint32_t buttons)
{
    script_buttons = buttons;
    script_pad     = true;
}
#endif

// A trigger is a switch for the engine: its default settings have no dead
// zone for these two axes (_functio.h), so any other value than 0 fires.
#define TRIGGER_ON 64

// The left stick as a direction pad, for the menus: on past half way, off
// again nearer to the middle.
static uint32_t stick_directions(const int32_t* axis, uint32_t before)
{
    const int32_t way[4] = {-axis[1], axis[1], -axis[0], axis[0]};  // up, down, left, right
    uint32_t      on     = 0;
    for (int i = 0; i < 4; i++) {
        const uint32_t bit = 1u << (BL_PAD_STICK_UP + i);
        on |= way[i] > (before & bit ? 10000 : 16000) ? bit : 0;
    }
    return on;
}

// What is down on the gamepad, in SDL's order with the stick's directions
// behind it. `st` comes from badge_hid_look().
static uint32_t pad_buttons(const badge_hid_state_t* st, int32_t* axis)
{
    static uint32_t stick;
    uint32_t        buttons = 0;
    memset(axis, 0, 6 * sizeof(axis[0]));
    // Not st->device_connected: it goes when any one of the devices goes.
    if (st->gamepad_seen && st->gamepad.valid) {
        const gamepad_report_t* g = &st->gamepad;
        axis[0]                   = (g->lx - 128) * 256;
        axis[1]                   = (g->ly - 128) * 256;
        axis[2]                   = (g->rx - 128) * 256;
        axis[3]                   = (g->ry - 128) * 256;
        axis[4]                   = g->lt >= TRIGGER_ON || g->buttons.l2 ? 32767 : 0;
        axis[5]                   = g->rt >= TRIGGER_ON || g->buttons.r2 ? 32767 : 0;
        const bool on[]           = {g->buttons.a,      g->buttons.b,    g->buttons.x,     g->buttons.y,  g->buttons.select,
                                     g->buttons.home,   g->buttons.start, g->buttons.l3,   g->buttons.r3, g->buttons.l1,
                                     g->buttons.r1,     g->dpad_up,      g->dpad_down,     g->dpad_left,  g->dpad_right};
        for (size_t i = 0; i < sizeof(on) / sizeof(on[0]); i++) {
            buttons |= on[i] ? 1u << i : 0;
        }
    }
#ifndef BLOOD_RELEASE
    if (script_pad) {
        buttons |= script_buttons;
    }
#endif
    stick = stick_directions(axis, stick);
    return buttons | stick;
}

static bool pad_there(const badge_hid_state_t* st)
{
#ifndef BLOOD_RELEASE
    if (script_pad) {
        return true;
    }
#endif
    return st->gamepad_seen && st->gamepad.valid;
}

static void sample(void)
{
    badge_hid_state_t st;
    badge_hid_look(&st);  // the changes of the gamepad one by one, none lost
    int32_t        axis[6];
    const uint32_t buttons = pad_buttons(&st, axis);
    const bool     there   = pad_there(&st);
    const uint32_t now     = st.mouse.buttons.val & 0x1f;
    const uint32_t clicked = st.mouse_pressed & 0x1f;

    taskENTER_CRITICAL(&lock);
    // What is down when a gamepad comes is no press. One that was unplugged
    // reads as let go.
    if (there && !pad_seen) {
        pad_changes.hidden = buttons;
    }
    if (there || pad_seen) {
        memcpy(pad_axis, axis, sizeof(axis));
        changes_add(&pad_changes, buttons);
        pad_seen = true;
    }
    if (st.mouse_seen) {
        // A click, or a release and a new click, between two looks
        const uint32_t before = mouse_changes.newest | mouse_changes.hidden;
        changes_add(&mouse_changes, (before | (clicked & ~now)) & ~(clicked & now & before));
        changes_add(&mouse_changes, now);
        mouse_seen = true;
    }
    taskEXIT_CRITICAL(&lock);
}

// What is down when the game starts was meant for the page before it.
static void first_look(void)
{
    badge_hid_state_t st;
    int32_t           axis[6];
    badge_hid_look(&st);
    pad_changes.hidden   = pad_there(&st) ? pad_buttons(&st, axis) : 0;
    mouse_changes.hidden = st.mouse_seen ? st.mouse.buttons.val & 0x1f : 0;
}

bool bl_pad_poll(bl_pad_t* pad, bl_take_t take)
{
    if (!pad_seen) {
        return false;
    }
    taskENTER_CRITICAL(&lock);
    memcpy(pad->axis, pad_axis, sizeof(pad_axis));
    pad->changed = changes_take(&pad_changes, take, &pad->buttons, &pad->pressed);
    taskEXIT_CRITICAL(&lock);
    return true;
}

uint32_t bl_pad_look(void)
{
    badge_hid_state_t st;
    int32_t           axis[6];
    badge_hid_look(&st);
    return pad_there(&st) ? pad_buttons(&st, axis) : 0;
}

// The mouse

bool bl_mouse_move(int* dx, int* dy)
{
    static int     last_x, last_y;
    static int64_t last_call;
    badge_hid_state_t st;
    badge_hid_take_state(&st, false, false);  // takes nothing away from sample()
    if (!st.mouse_seen) {
        return false;
    }
    const int64_t now = esp_timer_get_time();
    *dx               = st.mouse_x - last_x;
    *dy               = st.mouse_y - last_y;
    last_x            = st.mouse_x;
    last_y            = st.mouse_y;
    // What the hand did during a level load must not turn the player.
    if (now - last_call > 250000) {
        *dx = *dy = 0;
    }
    last_call = now;
    return *dx != 0 || *dy != 0;
}

bool bl_mouse_buttons(uint32_t* buttons, uint32_t* clicked, bl_take_t take)
{
    if (!mouse_seen) {
        return false;
    }
    taskENTER_CRITICAL(&lock);
    changes_take(&mouse_changes, take, buttons, clicked);
    taskEXIT_CRITICAL(&lock);
    return true;
}

int bl_mouse_wheel(void)
{
    static int        last_scroll;
    badge_hid_state_t st;
    badge_hid_take_state(&st, false, false);
    const int steps = st.mouse_scroll - last_scroll;
    last_scroll     = st.mouse_scroll;
    return steps;
}

void bl_buttons_forget(void)
{
    taskENTER_CRITICAL(&lock);
    changes_forget(&pad_changes);
    changes_forget(&mouse_changes);
    taskEXIT_CRITICAL(&lock);
}

// The tasks

static void drain(void* arg)
{
    (void)arg;
    bsp_input_event_t ev;
    while (!stopping) {
        const bool got = xQueueReceive(bsp_queue, &ev, pdMS_TO_TICKS(10)) == pdTRUE;
        sample();
        if (!got) {
            continue;
        }
        switch (ev.type) {
            case INPUT_EVENT_TYPE_SCANCODE:
                handle_scancode(ev.args_scancode.scancode);
                break;
            case INPUT_EVENT_TYPE_NAVIGATION:
                handle_navigation(&ev.args_navigation);
                break;
            case INPUT_EVENT_TYPE_ACTION:
                if (ev.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && ev.args_action.state) {
                    bl_tanmatsu_leave();
                } else if (ev.args_action.type == BSP_INPUT_ACTION_TYPE_AUDIO_JACK) {
                    bl_volume_jack();
                }
                break;
            default:
                break;
        }
    }
    drain_task = NULL;
    vTaskDelete(NULL);
}

static void start_usb(void)
{
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);  // it logs every report of a gamepad
    const esp_err_t boost = bsp_power_set_usb_host_boost_enabled(true);
    const esp_err_t res   = badge_hid_init(bsp_queue);
    ESP_LOGI(TAG, "USB keyboard, mouse and gamepad: power %s, host %s", esp_err_to_name(boost), esp_err_to_name(res));
}

// The USB host waits for the game's first seconds: it takes internal RAM
// and time that the start needs.
static void start_usb_later(void* arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(3000));
    if (!stopping) {
        start_usb();
    }
    vTaskDelete(NULL);
}

void bl_input_start(void)
{
    if (events != NULL) {
        return;
    }
    events = xQueueCreate(QUEUE_LENGTH, sizeof(bl_event_t));
    if (events == NULL || bsp_input_get_queue(&bsp_queue) != ESP_OK) {
        ESP_LOGE(TAG, "No input queue");
        return;
    }
    // The BSP reads the keyboard on a task of a low priority: with a game
    // that never waits on the same core, keys come late.
    char name[configMAX_TASK_NAME_LEN];
    strlcpy(name, "Tanmatsu coprocessor interrupt task", sizeof(name));
    TaskHandle_t keyboard = xTaskGetHandle(name);
    if (keyboard != NULL) {
        vTaskPrioritySet(keyboard, 7);
    } else {
        ESP_LOGW(TAG, "The keyboard's task was not found");
    }
    xQueueReset(bsp_queue);
    first_look();
    xTaskCreatePinnedToCore(drain, "bl-input", 4096, NULL, 6, &drain_task, 1);
}

void bl_input_start_usb(void)
{
    if (!usb_wanted && bsp_queue != NULL) {
        usb_wanted = true;
        xTaskCreatePinnedToCore(start_usb_later, "bl-usb", 4096, NULL, 3, NULL, 1);
    }
}

void bl_input_start_usb_now(void)
{
    if (!usb_wanted && bsp_input_get_queue(&bsp_queue) == ESP_OK) {
        usb_wanted = true;
        start_usb();
    }
}

void bl_input_stop(void)
{
    stopping = true;
    for (int i = 0; i < 50 && drain_task != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (badge_hid_deinit() == ESP_OK) {
        bsp_power_set_usb_host_boost_enabled(false);
    }
}

bool bl_input_poll(bl_event_t* event) { return events != NULL && xQueueReceive(events, event, 0) == pdTRUE; }

void bl_input_inject(uint8_t code, bool down)
{
    if (events != NULL) {
        send(code, down, BL_BAR_NONE);
    }
}

bool bl_input_overflowed(void)
{
    const bool was = overflowed;
    overflowed     = false;
    return was;
}
