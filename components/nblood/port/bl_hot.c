// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The engine's busiest functions run from PSRAM: a line of code that is not
// in the L2 cache costs 1305 cycles from flash and 187 from PSRAM (measured in
// tanmatsu-halflife and used in tanmatsu-quake3, where this comes from). They are linked for PSRAM
// (hot/hot.ld.in), and their bytes are in flash, in bl_hot_image
// (hot/fill_image.py). The copy is the app's first constructor; its place in
// the table is written by hand, because the C++ library's own constructors
// come before the first priority that GCC allows.
#include <stdint.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_cache.h"
#include "esp_log.h"
#include "esp_system.h"

extern const uint8_t bl_hot_image[];
extern uint8_t       _bl_hot_end[];

EXT_RAM_BSS_ATTR __attribute__((aligned(128))) uint8_t bl_hot_area[BL_HOT_KB * 1024];

void bl_hot_load(void) {
    const size_t size = (size_t)(_bl_hot_end - bl_hot_area);
    memcpy(bl_hot_area, bl_hot_image, size);
    // The code went in through the data cache: write it to PSRAM, and drop
    // what the instruction cache holds of that range.
    if (esp_cache_msync(bl_hot_area, size, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA) != ESP_OK ||
        esp_cache_msync(bl_hot_area, size, ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_TYPE_INST) != ESP_OK) {
        esp_system_abort("bl_hot: cache sync failed");
    }
    ESP_EARLY_LOGI("hot", "%u bytes of code to PSRAM", (unsigned)size);
}

static void (*const first_constructor)(void) __attribute__((used, section(".init_array.00010"))) = bl_hot_load;
