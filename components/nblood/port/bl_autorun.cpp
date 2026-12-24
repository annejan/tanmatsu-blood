// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A test run with nobody at the badge (debug builds only). The file
// /sd/blood/autorun.txt holds:
//
//   line 1   options for the engine, such as "-map E1M1", or "-" for none;
//            "cryptic" as the first one plays the add-on Cryptic Passage
//   line 2   the seconds until the app leaves, counted from its start
//   others   "<seconds> <what>", counted from the engine's first picture:
//            a key's name     tap it (0.1 s)
//            <key> down, up   hold it, let it go
//            shot             write the engine's picture to shotNN.bmp
//            volume <0-100>
//
// The file is renamed before the run, so a crash cannot start it again.
// The console then says "AUTORUN done" when everything is on the card.

#ifndef BLOOD_RELEASE

#include <atomic>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "bl_tanmatsu.h"
#include "bsp/device.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tpk_audio.h"
#include "tpk_sdlog.h"

static char const TAG[] = "autorun";

#define SCRIPT   BL_GAME_DIR "/autorun.txt"
#define DONE     BL_GAME_DIR "/autorun-done.txt"
#define GRACE_MS 20000  // for the way out, before the badge is restarted without it

struct step_t
{
    float   at;
    uint8_t code;  // 0: not a key
    int8_t  action;  // 0 tap, 1 down, 2 up, 3 shot, 4 volume
    uint8_t value;
};

static struct
{
    char const* name;
    uint8_t     code;
} const keys[] = {
    {"esc", 0x01},   {"enter", 0x1c}, {"space", 0x39}, {"tab", 0x0f},   {"up", 0xc8},    {"down", 0xd0}, {"left", 0xcb},
    {"right", 0xcd}, {"ctrl", 0x1d},  {"fire", 0x9d},  {"alt", 0x38},   {"shift", 0x2a}, {"f1", 0x3b},   {"f2", 0x3c},
    {"f3", 0x3d},    {"f4", 0x3e},    {"f5", 0x3f},    {"f6", 0x40},    {"f9", 0x43},    {"a", 0x1e},    {"c", 0x2e},
    {"d", 0x20},     {"s", 0x1f},     {"w", 0x11},     {"y", 0x15},     {"n", 0x31},     {"1", 0x02},    {"2", 0x03},
    {"3", 0x04},     {"4", 0x05},
};

#define MAX_STEPS 64
#define MAX_ARGS  8

static step_t              steps[MAX_STEPS];
static int                 step_count;
static unsigned            run_seconds;
static char                options[96];
static char const*         arguments[MAX_ARGS + 1];
static bool                active;
static std::atomic<int64_t> first_picture{0};
static std::atomic_bool    shot_wanted{false};

static void parse_step(char* line)
{
    char  what[16] = "", how[16] = "";
    float at;
    if (step_count >= MAX_STEPS || sscanf(line, "%f %15s %15s", &at, what, how) < 2)
        return;
    step_t step = {at, 0, 0, 0};
    if (strcasecmp(what, "shot") == 0)
        step.action = 3;
    else if (strcasecmp(what, "volume") == 0)
    {
        step.action = 4;
        step.value  = (uint8_t)atoi(how);
    }
    else
    {
        for (auto const& k : keys)
            if (strcasecmp(k.name, what) == 0)
                step.code = k.code;
        if (step.code == 0)
        {
            ESP_LOGW(TAG, "Unknown step: %s", what);
            return;
        }
        step.action = strcasecmp(how, "down") == 0 ? 1 : strcasecmp(how, "up") == 0 ? 2 : 0;
    }
    steps[step_count++] = step;
}

// The clock is a task of its own, so that a hang in the engine or a message
// that waits for a key does not keep the badge.
static void clock_task(void*)
{
    vTaskDelay(pdMS_TO_TICKS(run_seconds * 1000));
    ESP_LOGI(TAG, "AUTORUN time is over");
    bl_tanmatsu_leave();
    vTaskDelay(pdMS_TO_TICKS(GRACE_MS));
    ESP_LOGE(TAG, "AUTORUN the way out hangs");
    vTaskDelay(pdMS_TO_TICKS(1500));  // for the log's own task
    bsp_device_restart_to_launcher();
    for (;;)
        vTaskDelay(portMAX_DELAY);
}

static void script_task(void*)
{
    while (first_picture == 0)
        vTaskDelay(pdMS_TO_TICKS(20));
    for (int i = 0; i < step_count; i++)
    {
        step_t const& s    = steps[i];
        int64_t const wait = first_picture + (int64_t)(s.at * 1000000) - esp_timer_get_time();
        if (wait > 0)
            vTaskDelay(pdMS_TO_TICKS(wait / 1000));
        ESP_LOGI(TAG, "AUTORUN %.1f s: code 0x%02x, action %d", (double)s.at, s.code, s.action);
        switch (s.action)
        {
            case 0:
                bl_input_inject(s.code, true);
                vTaskDelay(pdMS_TO_TICKS(100));
                bl_input_inject(s.code, false);
                break;
            case 1: bl_input_inject(s.code, true); break;
            case 2: bl_input_inject(s.code, false); break;
            case 3: shot_wanted = true; break;
            case 4: tpk_audio_set_volume(s.value); break;
        }
    }
    vTaskDelete(nullptr);
}

// There is a script, so there may be nobody to end a normal game.
[[noreturn]] static void give_up(char const* why)
{
    ESP_LOGE(TAG, "AUTORUN failed: %s", why);
    tpk_sdlog_stop();
    vTaskDelay(pdMS_TO_TICKS(200));
    bsp_device_restart_to_launcher();
    for (;;)
        vTaskDelay(portMAX_DELAY);
}

static bool cryptic;

extern "C" bool bl_autorun_read(void)
{
    FILE* f = fopen(SCRIPT, "r");
    if (f == nullptr)
        return false;
    char line[96];
    bool ok = fgets(options, sizeof(options), f) != nullptr && fgets(line, sizeof(line), f) != nullptr
              && sscanf(line, "%u", &run_seconds) == 1 && run_seconds > 0;
    while (ok && fgets(line, sizeof(line), f) != nullptr)
        parse_step(line);
    fclose(f);
    remove(DONE);
    // Without the rename a crash would start the same run for ever.
    if (rename(SCRIPT, DONE) != 0)
        ok = false;
    if (!ok)
        give_up("the script cannot be used");
    options[strcspn(options, "\r\n")] = 0;
    ESP_LOGI(TAG, "AUTORUN start: \"%s\", %u s, %d steps", options, run_seconds, step_count);
    int   count = 0;
    char* rest  = nullptr;
    for (char* word = strtok_r(options, " ", &rest); word != nullptr && count < MAX_ARGS; word = strtok_r(nullptr, " ", &rest))
    {
        if (strcasecmp(word, "cryptic") == 0)
            cryptic = true;
        else if (strcmp(word, "-") != 0)
            arguments[count++] = word;
    }
    if (xTaskCreatePinnedToCore(clock_task, "bl-autoclock", 4096, nullptr, 8, nullptr, 1) != pdPASS)
        give_up("no memory for its clock");
    active = true;
    xTaskCreatePinnedToCore(script_task, "bl-autorun", 4096, nullptr, 3, nullptr, 1);
    return true;
}

extern "C" bool bl_autorun_active(void) { return active; }

extern "C" bool bl_autorun_cryptic(void) { return cryptic; }

extern "C" char const* const* bl_autorun_arguments(void) { return arguments; }

static void put32(uint8_t* p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

// On the game's task, for every picture.
extern "C" void bl_autorun_picture(uint8_t const* pixels, int width, int height, uint16_t const* palette)
{
    if (!active)
        return;
    if (first_picture == 0)
    {
        first_picture = esp_timer_get_time();
        ESP_LOGI(TAG, "AUTORUN first picture, %u ms after the boot", (unsigned)(first_picture / 1000));
    }
    if (!shot_wanted.exchange(false))
        return;
    static int     number;
    static uint8_t header[54 + 1024];
    memset(header, 0, sizeof(header));
    header[0] = 'B';
    header[1] = 'M';
    put32(header + 2, sizeof(header) + width * height);
    put32(header + 10, sizeof(header));
    put32(header + 14, 40);
    put32(header + 18, width);
    put32(header + 22, (uint32_t)-height);  // from the top down
    header[26] = 1;
    header[28] = 8;
    for (int i = 0; i < 256; i++)
    {
        header[54 + i * 4]     = (uint8_t)((palette[i] & 31) << 3);
        header[54 + i * 4 + 1] = (uint8_t)(((palette[i] >> 5) & 63) << 2);
        header[54 + i * 4 + 2] = (uint8_t)((palette[i] >> 11) << 3);
    }
    char name[48];
    snprintf(name, sizeof(name), BL_GAME_DIR "/shot%02d.bmp", number++);
    FILE*      f  = fopen(name, "wb");
    bool const ok = f != nullptr && fwrite(header, sizeof(header), 1, f) == 1 && fwrite(pixels, width * height, 1, f) == 1;
    if (f != nullptr)
        fclose(f);
    ESP_LOGI(TAG, "AUTORUN %s %s", name, ok ? "written" : "failed");
}

#endif
