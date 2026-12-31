// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// port/bl_volume.c: whose volume is it at the start, and when is one saved?

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "bl_volume.c"

static int  now = -1, launcher = 70;
void        tpk_audio_set_volume(int percent) { now = percent < 0 ? 0 : percent > 100 ? 100 : percent; }
int         tpk_audio_get_volume(void) { return now; }
int         tpk_audio_launcher_volume(void) { return launcher; }

static int checks, failed;
static void check(const char* what, bool right)
{
    checks++;
    if (!right) {
        failed++;
        printf("FAILED %s: %d\n", what, now);
    }
}
static void restart(void) { own = changed = false, now = -1, bl_volume_start(); }
static void file_says(const char* text)
{
    FILE* f = fopen(VOLUME_FILE, "w");
    fputs(text, f);
    fclose(f);
}

int main(void)
{
    restart();
    check("the launcher's", now == 70);
    bl_volume_save();
    check("nothing chosen, no file", access(VOLUME_FILE, F_OK) != 0);
    launcher = 40;
    bl_volume_jack();
    check("headphones: the launcher's for them", now == 40);
    bl_volume_step(5);
    bl_volume_save();
    launcher = 90;
    bl_volume_jack();
    check("headphones do not change the player's", now == 45);
    restart();
    check("the player's comes back", now == 45);
    for (int i = 0; i < 20; i++) {
        bl_volume_step(-5);
    }
    bl_volume_save();
    restart();
    check("0 is a volume", now == 0);
    file_says("volume 400\n");
    restart();
    check("a file that is wrong", now == 90);
    file_says("");
    restart();
    check("an empty file", now == 90);
    unlink(VOLUME_FILE);
    printf("volume: %d of %d right\n", checks - failed, checks);
    return failed != 0;
}
