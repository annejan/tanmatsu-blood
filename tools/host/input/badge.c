// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The badge's side of the input test: the port kit's USB code
// (badge_hid_host.c) and port/bl_input.c. The reports go in where the USB host
// gives them, and test_pass() runs what the input task does every 10 ms.

#include <stdio.h>
#include <string.h>

#define esp_timer_get_time stub_timer
#include "esp_timer.h"
#undef esp_timer_get_time
static int64_t now_us = 1000000;
int64_t        test_now(void) { return now_us; }
#define esp_timer_get_time test_now

#include <assert.h>

#include "badge_hid_host.c"
#undef TAG

// What bl_input_start() calls, and this test does not
#ifndef configMAX_TASK_NAME_LEN
#define configMAX_TASK_NAME_LEN 16
#endif
#define xTaskGetHandle(name)         ((TaskHandle_t)NULL)
#define vTaskPrioritySet(task, prio) ((void)(task), (void)(prio))
#define xQueueReset(queue)           ((void)(queue))
#define esp_log_level_set(tag, level) ((void)0)
#define TAG                          BL_TAG
#include "bl_input.c"

void bl_tanmatsu_leave(void) {}
void bl_volume_step(int percent) { (void)percent; }
void bl_volume_jack(void) {}
void bl_video_toggle_fps(void) {}

BaseType_t xQueueReceive(QueueHandle_t queue, void* item, TickType_t time) { (void)queue, (void)item, (void)time; return 0; }
BaseType_t xQueueSend(QueueHandle_t queue, const void* item, TickType_t time) { (void)queue, (void)item, (void)time; return 1; }

static gamepad_report_t gamepad_now;
static mouse_report_t   mouse_now;
gamepad_report_t handle_gamepad_event(const uint8_t* const data, const int length) { (void)data, (void)length; return gamepad_now; }
mouse_report_t   handle_mouse_event(const uint8_t* const data, const int length) { (void)data, (void)length; return mouse_now; }

static const uint8_t data[8];

// `buttons`: the port's bits, bl_pad_t. `ly`: the left stick, 0 up to 255 down.
void test_pad(uint32_t buttons, int ly)
{
    gamepad_now               = (gamepad_report_t){.lx = 128, .ly = (uint8_t)ly, .rx = 128, .ry = 128, .valid = true};
    gamepad_now.buttons.a     = buttons >> BL_PAD_A & 1;
    gamepad_now.buttons.b     = buttons >> BL_PAD_B & 1;
    gamepad_now.buttons.start = buttons >> BL_PAD_START & 1;
    gamepad_now.dpad_up       = buttons >> BL_PAD_UP & 1;
    gamepad_now.dpad_down     = buttons >> BL_PAD_DOWN & 1;
    // As the drivers do: the direction pad is in the buttons' value as well.
    gamepad_now.buttons.up    = gamepad_now.dpad_up;
    gamepad_now.buttons.down  = gamepad_now.dpad_down;
    hid_host_generic_report_callback(data, sizeof(data));
}

void test_mouse(int dy, int buttons)
{
    mouse_now             = (mouse_report_t){.y_displacement = (int16_t)dy, .valid = true};
    mouse_now.buttons.val = (uint8_t)buttons;
    hid_host_mouse_report_callback(data, sizeof(data));
}

void test_pass(int ms)
{
    for (int i = 0; i < ms; i++) {
        now_us += 1000;
        if (now_us / 1000 % 10 == 0) {
            sample();
        }
    }
}

void test_start(void) { first_look(); }
