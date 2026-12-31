// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Starts NBlood on a task of its own and gives it a way out: leaving the
// game and the power button go back to the launcher.

#include <atomic>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "compat.h"
#include "baselayer.h"
#include "log.h"

#include "bl_tanmatsu.h"
#include "bsp/device.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_profiler.h"
#include "tpk_sdlog.h"

static char const TAG[] = "blood";

#define GAME_STACK_SIZE  (256 * 1024)  // in PSRAM; the engine was made for a megabyte or more
#define LEAVE_TIMEOUT_MS 6000          // for the game to stop after the power button

static TaskHandle_t     game_task, leave_task;
static bl_fatal_fn      show_error;
static char const*      ini_name;
extern "C" uint8_t      bl_hot_area[], _bl_hot_end[];  // bl_hot.c
static std::atomic_bool leaving{false};

// A failed allocation is logged at once, at most 5 lines a second.
static void alloc_failed(size_t size, uint32_t caps, char const* function)
{
    static int64_t window;
    static int     lines;
    int64_t const  now = esp_timer_get_time();
    if (now - window > 1000000)
    {
        window = now;
        lines  = 0;
    }
    if (++lines > 5)
        return;
    ESP_LOGW(TAG, "Allocation of %u bytes (caps 0x%x) failed in %s; internal %u free, PSRAM %u free", (unsigned)size,
             (unsigned)caps, function ? function : "?", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

static void log_memory(char const* when)
{
    ESP_LOGI(TAG, "Memory %s: internal %u free, largest %u; PSRAM %u free, largest %u", when,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}

// What main() in sdlayer.cpp does.
static void run_game(void*)
{
    // No warm-up of 20 frames, no start window; the data is in the folder
    // that a name without a slash means (bl_files.c).
    static char const* argv[] = {"nblood", "-usecwd", "-nosetup", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    int                argc   = 3;
    // This option also turns the demos behind the menu off.
    if (ini_name != nullptr && strcasecmp(ini_name, "BLOOD.INI") != 0)
    {
        argv[argc++] = "-ini";
        argv[argc++] = ini_name;
    }
#ifndef BLOOD_RELEASE
    if (bl_autorun_active())
        for (char const* const* a = bl_autorun_arguments(); *a != nullptr; ++a)
            argv[argc++] = *a;
#endif
    ESP_LOGI(TAG, "Starting NBlood with %s: internal %u free, PSRAM %u free", ini_name ? ini_name : "BLOOD.INI",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    tpk_sdlog_flush();

    bl_files_start();
    engineSetupAllocator();
    int    log_argc = argc;
    char** log_argv = const_cast<char**>(argv);
    engineSetupLogging(log_argc, log_argv);

    int const result = app_main(argc, argv);
    ESP_LOGI(TAG, "The game ended: %d", result);
    bl_tanmatsu_quit();
}

#ifndef BLOOD_RELEASE
// Every few seconds: pictures shown, sound cost, card reads, free memory.
// Free sizes only: a walk through the heap makes the panel blink.
static void heartbeat(void*)
{
    uint32_t last_shown = 0;
    int64_t  last       = esp_timer_get_time();
    unsigned beat = 0, stack_left = 0;
    for (;;)
    {
        vTaskDelay(pdMS_TO_TICKS(4000));
        int64_t const       now = esp_timer_get_time();
        tpk_display_stats_t shown;
        tpk_display_get_stats(&shown);
        uint32_t reads, bytes, read_us;
        bl_files_take_stats(&reads, &bytes, &read_us);
        uint32_t const span = (uint32_t)((now - last) / 1000);
        uint32_t       music_ready, music_empty;
        uint32_t const music_us = bl_music_take_us(&music_ready, &music_empty);
        // This one reads all of the stack that was never used, from PSRAM.
        if (beat++ % 16 == 0 && game_task != nullptr)
            stack_left = (unsigned)uxTaskGetStackHighWaterMark(game_task);
        ESP_LOGI(TAG,
                 "alive: %u pictures shown in %u ms; mixer %u us a second; music %u us a second, %u ms ready, %u times empty; card %u reads, %u K, %u ms; internal %u free, "
                 "PSRAM %u free, stack %u left",
                 (unsigned)(shown.presented - last_shown), (unsigned)span,
                 (unsigned)((uint64_t)bl_audio_take_us() * 1000 / span),
                 (unsigned)((uint64_t)music_us * 1000 / span), (unsigned)music_ready, (unsigned)music_empty, (unsigned)reads, (unsigned)(bytes / 1024),
                 (unsigned)(read_us / 1000), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 stack_left);
        last_shown = shown.presented;
        last       = now;
        tpk_sdlog_sync();
    }
}
#endif

extern "C" void bl_tanmatsu_start(bl_fatal_fn fatal, char const* ini)
{
    show_error = fatal;
    ini_name   = ini;
#if CONFIG_PM_ENABLE
    // The sdkconfig turns on frequency scaling. The game wants full speed.
    static esp_pm_lock_handle_t pm_lock;
    if (esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "blood", &pm_lock) == ESP_OK)
        esp_pm_lock_acquire(pm_lock);
#endif
    heap_caps_register_failed_alloc_callback(alloc_failed);
    log_memory("before the frame");
    bl_video_reserve();
    log_memory("after the frame");
    bl_input_start();  // the power button also works while the game loads

    if (xTaskCreatePinnedToCoreWithCaps(run_game, "bl-game", GAME_STACK_SIZE, nullptr, 5, &game_task, 0,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
        != pdPASS)
        bl_tanmatsu_fatal("Not enough memory to start the game.");
#ifndef BLOOD_RELEASE
    xTaskCreatePinnedToCore(heartbeat, "bl-heartbeat", 6144, nullptr, 2, nullptr, 1);
    // The last minute before the quit, for port-kit/tools/profile_report.py.
    tpk_profiler_code_range(bl_hot_area, _bl_hot_end);
    tpk_profiler_start(game_task, 0);
#endif
    // The functions that run from PSRAM: a stall record names them too.
    tpk_crashlog_code_range(bl_hot_area, _bl_hot_end);
    tpk_crashlog_watch();
}

extern "C" void bl_tanmatsu_fatal(char const* message)
{
    static std::atomic_flag once = ATOMIC_FLAG_INIT;
    ESP_LOGE(TAG, "The game cannot go on: %s", message);
    if (!once.test_and_set() && show_error != nullptr)
    {
        static char text[256];
        strlcpy(text, message, sizeof(text));
        // Lines of at most 44 characters for the error screen.
        int column = 0, space = -1;
        for (int i = 0; text[i] != 0; ++i)
        {
            if (text[i] == '\n')
            {
                column = 0;
                space  = -1;
                continue;
            }
            if (text[i] == ' ')
                space = i;
            if (++column > 44 && space >= 0)
            {
                text[space] = '\n';
                column      = i - space;
                space       = -1;
            }
        }
        tpk_crashlog_pause(true);
        bl_audio_stop();
        tpk_sdlog_flush();
        bl_video_stop();
        bl_input_stop();
        show_error(text);  // waits for a key and goes to the launcher
    }
    bl_tanmatsu_quit();
}

extern "C" void bl_tanmatsu_quit(void)
{
    // The game that stops and the power button can both get here.
    static std::atomic_flag quitting = ATOMIC_FLAG_INIT;
    if (quitting.test_and_set())
        for (;;)
            vTaskDelay(portMAX_DELAY);
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "Quitting to the launcher");
#ifndef BLOOD_RELEASE
    tpk_profiler_stop(BL_GAME_DIR "/blood-profile.bin");
#endif
    // Nothing may keep running that could hold the badge on a blank screen:
    // the sound, the last picture, USB.
    bl_audio_stop();
    bl_video_stop();
    bl_input_stop();
    bl_volume_save();
    tpk_sdlog_flush();
    tpk_sdlog_stop();
#ifndef BLOOD_RELEASE
    if (bl_autorun_active())
    {
        ESP_LOGI(TAG, "AUTORUN done");  // on the console: the files are complete
        vTaskDelay(pdMS_TO_TICKS(200));
    }
#endif
    bsp_device_restart_to_launcher();
    for (;;)
        vTaskDelay(portMAX_DELAY);
}

extern "C" bool bl_tanmatsu_leaving(void) { return leaving; }

static void leave(void*)
{
    // A second press, or a game that loads or hangs: leave without it.
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LEAVE_TIMEOUT_MS)) == 0)
        ESP_LOGW(TAG, "The game did not stop in time");
    bl_tanmatsu_quit();
}

extern "C" void bl_tanmatsu_leave(void)
{
    if (leaving.exchange(true))
    {
        if (leave_task != nullptr)
            xTaskNotifyGive(leave_task);
        return;
    }
    ESP_LOGI(TAG, "The power button: the game is asked to stop");
    // 8 KB: the quit writes files and stops USB on this stack.
    xTaskCreatePinnedToCore(leave, "bl-leave", 8192, nullptr, 7, &leave_task, 1);
}

// exit() from anywhere in the engine goes back to the launcher.
extern "C" void __wrap_exit(int status)
{
    ESP_LOGI(TAG, "exit(%d)", status);
    bl_tanmatsu_quit();
}

// timer.cpp asks enet for the time (../CMakeLists.txt).
extern "C" void bl_gettime(struct timespec* ts)
{
    int64_t const now = esp_timer_get_time();
    ts->tv_sec        = now / 1000000;
    ts->tv_nsec       = (long)(now % 1000000) * 1000;
}

// Cryptic Passage comes with two tile files of its own (tiles.cpp).
extern "C" char const* bl_art_name(int number, char const* name)
{
    static int8_t have[2] = {-1, -1};
    if ((number != 7 && number != 15) || ini_name == nullptr || strcasecmp(ini_name, "CRYPTIC.INI") != 0)
        return name;
    int const         i    = number == 15;
    char const* const file = i ? "CPART15.AR_" : "CPART07.AR_";
    if (have[i] < 0)
    {
        have[i] = access(file, F_OK) == 0;
        if (!have[i])
            ESP_LOGW(TAG, "Cryptic Passage: %s is missing", file);
    }
    return have[i] ? file : name;
}
