// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Blood (NBlood) for the Tanmatsu: brings up the badge, reports a crash of
// the previous run, finds the game data on the SD card, asks which game to
// play when the Cryptic Passage add-on is there too, and hands over to the
// engine (components/nblood). From tanmatsu-homm2's main.c (f7dba7e).
//
// The order is the port kit's (examples/minimal/main/main.c): the crash
// record first, then the SD log, the build stamp and the report. A run after
// a crash only reports it and goes back to the launcher. The screens are
// tanmatsu-shadowwarrior's (main/main.c, 11e5f4c): a message closes on a key
// press only.

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/storage.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "bl_tanmatsu.h"
#include "nvs_flash.h"
#include "pax_fonts.h"
#include "pax_gfx.h"
#include "pax_text.h"
#include "tpk_crashlog.h"
#include "tpk_sdlog.h"

static const char TAG[] = "main";

static bool panel_pixels;  // screen_begin() draws in the driver's memory

// A picture as large as the panel, turned the way the panel is, with the
// title on it. Only before the game owns the display.
static bool screen_begin(pax_buf_t* fb, size_t* h_res, size_t* v_res) {
    bsp_display_color_format_t format = 0;
    bsp_display_endianness_t   endian = 0;
    if (bsp_display_get_parameters(h_res, v_res, &format, &endian) != ESP_OK) {
        return false;
    }
    // Our own memory: when pax finds none, it frees the pax_buf_t itself,
    // which is on the stack here.
    const size_t bytes  = (*h_res * *v_res * 2 + 63) & ~(size_t)63;
    void*        pixels = heap_caps_aligned_calloc(64, 1, bytes, MALLOC_CAP_SPIRAM);
    if (pixels == NULL) {
        // The game ran out of memory: draw in the panel's own picture.
        esp_lcd_panel_handle_t panel = NULL;
        if (bsp_display_get_panel(&panel) != ESP_OK || esp_lcd_dpi_panel_get_frame_buffer(panel, 1, &pixels) != ESP_OK) {
            return false;
        }
        panel_pixels = true;
    }
    pax_buf_init(fb, pixels, *h_res, *v_res, PAX_BUF_16_565RGB);
    pax_buf_reversed(fb, endian == BSP_DISPLAY_ENDIAN_BIG);
    switch (bsp_display_get_default_rotation()) {
        case BSP_DISPLAY_ROTATION_90:
            pax_buf_set_orientation(fb, PAX_O_ROT_CCW);
            break;
        case BSP_DISPLAY_ROTATION_180:
            pax_buf_set_orientation(fb, PAX_O_ROT_HALF);
            break;
        case BSP_DISPLAY_ROTATION_270:
            pax_buf_set_orientation(fb, PAX_O_ROT_CW);
            break;
        default:
            break;
    }
    pax_background(fb, 0xFF000000);
    pax_draw_text(fb, 0xFFC01818, pax_font_sky_mono, 24, 48, 40, "Blood (NBlood)");
    return true;
}

static void screen_end(pax_buf_t* fb, size_t h_res, size_t v_res, const char* footer) {
    pax_draw_text(fb, 0xFFA0A0A0, pax_font_sky_mono, 16, 48, pax_buf_get_height(fb) - 56, footer);
    bsp_display_blit(0, 0, h_res, v_res, pax_buf_get_pixels(fb));
    bsp_display_wait(UINT32_MAX);
    void* pixels = (void*)pax_buf_get_pixels(fb);
    pax_buf_destroy(fb);
    if (!panel_pixels) {
        heap_caps_free(pixels);
    }
    panel_pixels = false;
}

static void show_screen(const char* message, const char* footer) {
    pax_buf_t fb    = {0};
    size_t    h_res = 0, v_res = 0;
    if (screen_begin(&fb, &h_res, &v_res)) {
        pax_draw_text(&fb, 0xFFFFFFFF, pax_font_sky_mono, 16, 48, 80, message);
        screen_end(&fb, h_res, v_res, footer);
    }
}

// A test run has nobody to press the key.
#ifdef BLOOD_RELEASE
#define MESSAGE_TIME portMAX_DELAY
#else
#define MESSAGE_TIME pdMS_TO_TICKS(60000)
#endif

// Shows a message until a key goes down, then returns to the launcher.
static void fatal_message(const char* message) {
    ESP_LOGE(TAG, "%s", message);
    tpk_sdlog_flush();
    show_screen(message, "Press any key to return to the launcher");
    QueueHandle_t queue = NULL;
    if (bsp_input_get_queue(&queue) == ESP_OK) {
        // A key that was down when the game stopped is released about now:
        // that is not an answer. A mouse sends no scancodes.
        vTaskDelay(pdMS_TO_TICKS(500));
        xQueueReset(queue);
        bsp_input_event_t event;
        while (xQueueReceive(queue, &event, MESSAGE_TIME) == pdTRUE) {
            if (event.type == INPUT_EVENT_TYPE_SCANCODE &&
                (event.args_scancode.scancode & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0) {
                break;
            }
        }
    }
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
}

// What a press on the page below asks for.
typedef enum { PICK_NOTHING, PICK_UP, PICK_DOWN, PICK_PLAY, PICK_LEAVE } pick_t;

static pick_t pick_from_key(const bsp_input_event_t* event) {
    if (event->type == INPUT_EVENT_TYPE_SCANCODE) {
        switch (event->args_scancode.scancode) {  // a release has another code
            case BSP_INPUT_SCANCODE_ENTER:
            case BSP_INPUT_SCANCODE_SPACE:
                return PICK_PLAY;
            case BSP_INPUT_SCANCODE_ESC:
                return PICK_LEAVE;
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_UP:
                return PICK_UP;
            case BSP_INPUT_SCANCODE_ESCAPED_GREY_DOWN:
                return PICK_DOWN;
            default:
                return PICK_NOTHING;
        }
    }
    if (event->type == INPUT_EVENT_TYPE_NAVIGATION && event->args_navigation.state) {
        if (event->args_navigation.key == BSP_INPUT_NAVIGATION_KEY_VOLUME_UP) {
            bl_volume_step(5);
        } else if (event->args_navigation.key == BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN) {
            bl_volume_step(-5);
        }
    }
    if (event->type == INPUT_EVENT_TYPE_ACTION) {
        if (event->args_action.type == BSP_INPUT_ACTION_TYPE_AUDIO_JACK) {
            bl_volume_jack();
        } else if (event->args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event->args_action.state) {
            return PICK_LEAVE;
        }
    }
    return PICK_NOTHING;
}

static pick_t pick_from_pad(uint32_t pressed) {
    if (pressed & (1u << BL_PAD_UP | 1u << BL_PAD_STICK_UP)) {
        return PICK_UP;
    }
    if (pressed & (1u << BL_PAD_DOWN | 1u << (BL_PAD_STICK_UP + 1))) {
        return PICK_DOWN;
    }
    if (pressed & (1u << BL_PAD_A | 1u << BL_PAD_START)) {
        return PICK_PLAY;
    }
    return pressed & (1u << BL_PAD_B) ? PICK_LEAVE : PICK_NOTHING;
}

// Asks which game to play, with the badge's keys or a gamepad. NULL: back to
// the launcher.
static const char* pick_game(void) {
    static const struct {
        const char* title;
        const char* ini;
    } games[] = {{"Blood", "BLOOD.INI"}, {"Cryptic Passage", "CRYPTIC.INI"}};
    const int     count = sizeof(games) / sizeof(games[0]);
    int           row   = 0;
    QueueHandle_t queue = NULL;
    if (bsp_input_get_queue(&queue) != ESP_OK) {
        return games[0].ini;
    }
    // The picture's internal RAM first: the USB host takes some as well.
    bl_video_reserve();
    bl_input_start_usb_now();
    uint32_t pad_down = bl_pad_look();
    for (;;) {
        pax_buf_t fb    = {0};
        size_t    h_res = 0, v_res = 0;
        if (screen_begin(&fb, &h_res, &v_res)) {
            for (int i = 0; i < count; i++) {
                const int y = 140 + i * 48;
                if (i == row) {
                    pax_simple_rect(&fb, 0xFF601010, 40, y - 10, 500, 40);
                }
                pax_draw_text(&fb, 0xFFFFFFFF, pax_font_sky_mono, 24, 56, y, games[i].title);
            }
            screen_end(&fb, h_res, v_res, "Up, Down: choose   Enter or A: play   Esc or B: launcher");
        }
        for (bool drawn = true; drawn;) {
            bsp_input_event_t event;
            pick_t            pick = PICK_NOTHING;
            if (xQueueReceive(queue, &event, pdMS_TO_TICKS(20)) == pdTRUE) {
                pick = pick_from_key(&event);
            }
            if (pick == PICK_NOTHING) {
                const uint32_t down = bl_pad_look();
                pick                = pick_from_pad(down & ~pad_down);
                pad_down            = down;
            }
            switch (pick) {
                case PICK_NOTHING:
                    break;
                case PICK_PLAY:
                    ESP_LOGI(TAG, "Playing %s", games[row].title);
                    return games[row].ini;
                case PICK_LEAVE:
                    return NULL;
                default:
                    row   = (row + (pick == PICK_UP ? count - 1 : 1)) % count;
                    drawn = false;
                    break;
            }
        }
    }
}

// The BSP owns the SD card. A card that was busy in the launcher a moment ago
// can need a second try.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        // The engine keeps its archives open: BLOOD.RFF, GUI.RFF, SOUNDS.RFF,
        // a tile file, a song and a save, next to the log.
        err = bsp_storage_mount_advanced(BSP_STORAGE_TYPE_SDCARD, BL_SD_MOUNT, 32, false);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

static bool exists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0;
}

void app_main(void) {
    const bool crashed = tpk_crashlog_pending();

    // Never erase NVS here: the launcher's settings (WiFi) live in it.
    nvs_flash_init();

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,  // the PPA draws into one while the other is on screen
            },
    };
    esp_err_t res = bsp_device_initialize(&bsp_configuration);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize the BSP: %s", esp_err_to_name(res));
        bsp_device_restart_to_launcher();
        return;
    }

    if (mount_sd_card() != ESP_OK) {
        if (crashed) {
            bsp_device_restart_to_launcher();
        }
        fatal_message("No SD card found.\n\n"
                      "Copy the files of the DOS game Blood to the\n"
                      "folder " BL_FOLDER " on the SD card.");
        return;
    }

    mkdir(BL_GAME_DIR, 0777);
#ifndef BLOOD_RELEASE
    // No serial console on the Tanmatsu: the log goes to the card.
    tpk_sdlog_start(BL_GAME_DIR "/blood-log.txt", BL_GAME_DIR "/blood-log.old.txt");
#endif
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);

    // The build stamp changes at every link: it names the build of this log.
    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "Blood for Tanmatsu %s, ELF %s", app->version, elf);

    // A crash early in start-up must not take its own report with it. A
    // release has no log: its report is this file.
    tpk_crashlog_report_file(BL_GAME_DIR "/crash.txt");
    tpk_sdlog_flush();
    if (crashed) {
        // This run only reports the crash of the previous one.
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }

#ifndef BLOOD_RELEASE
    // Before anything that waits for a key.
    const bool alone = bl_autorun_read();
#endif

    // FAT does not tell upper case from lower case: one name finds both.
    static const char* const needed[] = {"BLOOD.RFF", "GUI.RFF", "SOUNDS.RFF", "BLOOD.INI", "SURFACE.DAT", "TILES000.ART"};
    for (size_t i = 0; i < sizeof(needed) / sizeof(needed[0]); i++) {
        char path[64];
        snprintf(path, sizeof(path), BL_GAME_DIR "/%s", needed[i]);
        if (!exists(path)) {
            char text[320];
            snprintf(text, sizeof(text),
                     "Game data not found: %s\n\n"
                     "Copy the files of the DOS game Blood to the\n"
                     "folder " BL_FOLDER " on the SD card. In the Steam\n"
                     "release they are in the folder DOS/C/BLOOD.",
                     needed[i]);
            fatal_message(text);
            return;
        }
    }

    bl_volume_start();

    // The add-on Cryptic Passage: its own episode file and maps.
    const char* ini = "BLOOD.INI";
#ifndef BLOOD_RELEASE
    if (alone && bl_autorun_cryptic()) {
        ini = "CRYPTIC.INI";
    }
#endif
#ifndef BLOOD_RELEASE
    const bool ask = !alone || bl_autorun_pick();
#else
    const bool ask = true;
#endif
    if (ask && exists(BL_GAME_DIR "/CRYPTIC.INI") && exists(BL_GAME_DIR "/CP01.MAP")) {
        ini = pick_game();
        if (ini == NULL) {
            bl_input_stop();
            bl_volume_save();
            tpk_sdlog_stop();
            bsp_device_restart_to_launcher();
            return;
        }
    }

    show_screen("Loading...", "Power button: leave the game");
    tpk_sdlog_flush();
    bl_tanmatsu_start(fatal_message, ini);
}
