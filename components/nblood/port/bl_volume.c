// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The badge's volume. The game starts at the launcher's. When the player
// changes it here, with the volume keys, the game keeps that one in a file of
// its own: only then is there a file, so that the launcher's volume of one day
// does not become the game's for good (tanmatsu-port-kit, "The volume at the
// start"). The volumes in the game's menus are the engine's own.

#include <stdbool.h>
#include <stdio.h>

#include "bl_tanmatsu.h"
#include "esp_log.h"
#include "tpk_audio.h"

static const char TAG[] = "volume";

#ifndef VOLUME_FILE
#define VOLUME_FILE BL_GAME_DIR "/volume.txt"
#endif

static bool own;      // the player set it in the game
static bool changed;  // since it was written

static int saved(void)
{
    int   percent = -1;
    FILE* f       = fopen(VOLUME_FILE, "r");
    if (f != NULL) {
        if (fscanf(f, "volume %d", &percent) != 1 || percent < 0 || percent > 100) {
            percent = -1;
        }
        fclose(f);
    }
    return percent;
}

void bl_volume_start(void)
{
    // First, and always: this call reads the flash chip, which only a task
    // with its stack in internal RAM may do. Later calls do not.
    const int launcher = tpk_audio_launcher_volume();
    const int percent  = saved();
    own                = percent >= 0;
    tpk_audio_set_volume(own ? percent : launcher);
    ESP_LOGI(TAG, "Volume %d, %s", tpk_audio_get_volume(), own ? "set in the game" : "as in the launcher");
}

void bl_volume_step(int percent)
{
    tpk_audio_set_volume(tpk_audio_get_volume() + percent);
    own = changed = true;
}

void bl_volume_jack(void)
{
    // The launcher has one for headphones and one for the speaker.
    if (!own) {
        tpk_audio_set_volume(tpk_audio_launcher_volume());
    }
}

void bl_volume_save(void)
{
    if (!changed) {
        return;
    }
    changed = false;
    FILE* f = fopen(VOLUME_FILE, "w");
    if (f == NULL) {
        ESP_LOGW(TAG, "No %s", VOLUME_FILE);
        return;
    }
    fprintf(f, "volume %d\n", tpk_audio_get_volume());
    fclose(f);
}
