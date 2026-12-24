// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The sound driver under the engine's mixer, in place of
// audiolib/src/driver_sdl.cpp and with its names (drivers.cpp). The audio
// task of tpk_audio pulls 16-bit stereo blocks from the mixer, on core 1.
//
// The mixer runs at half the codec's rate: no sound of the game is above
// 22050 Hz, and the MIDI music costs half as much. Each frame becomes two.

#include "driver_sdl.h"

#include "compat.h"
#include "multivoc.h"

#include <string.h>

#include "bl_tanmatsu.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "tpk_audio.h"

static char const TAG[] = "audio";

char  SDLAudioDriverName[16];
char* SDLAudioDriverNameEnv;

static int16_t const* page;  // the rest of the block that plays now
static int            page_frames;
static int16_t        last[2];

static char* buffer;
static int   buffer_size, buffer_count, buffer_current;
static void (*mix)(void);

static SemaphoreHandle_t lock;
static bool              started, playing;
static volatile uint32_t mix_us;

static void fill(int16_t* out, int frames)
{
    xSemaphoreTakeRecursive(lock, portMAX_DELAY);
    if (!playing || buffer == nullptr || mix == nullptr)
    {
        xSemaphoreGiveRecursive(lock);
        memset(out, 0, (size_t)frames * 2 * sizeof(int16_t));
        return;
    }
    int64_t const t0 = esp_timer_get_time();
    for (int left = frames / 2; left > 0;)
    {
        if (page_frames == 0)
        {
            mix();
            if (++buffer_current >= buffer_count)
                buffer_current = 0;
            page        = (int16_t const*)(buffer + buffer_current * buffer_size);
            page_frames = buffer_size / (2 * (int)sizeof(int16_t));
        }
        int const n = min(left, page_frames);
        for (int i = 0; i < n; ++i, page += 2, out += 4)
        {
            out[0]  = (int16_t)((last[0] + page[0]) >> 1);
            out[1]  = (int16_t)((last[1] + page[1]) >> 1);
            out[2]  = page[0];
            out[3]  = page[1];
            last[0] = page[0];
            last[1] = page[1];
        }
        left -= n;
        page_frames -= n;
    }
    bl_music_mix(out - 2 * frames, frames);
    mix_us = mix_us + (uint32_t)(esp_timer_get_time() - t0);
    xSemaphoreGiveRecursive(lock);
}

extern "C" uint32_t bl_audio_take_us(void)
{
    uint32_t const us = mix_us;
    mix_us            = 0;
    return us;
}

extern "C" void bl_audio_stop(void)
{
    if (started)
        tpk_audio_stop();
    started = false;
}

int         SDLDrv_GetError(void) { return 0; }
const char* SDLDrv_ErrorString(int) { return "Tanmatsu audio."; }
void        SDLDrv_PCM_PrintDrivers(void) {}
int         SDLDrv_PCM_CheckDriverName(char const*) { return false; }
char const* SDLDrv_PCM_GetDriverName(void) { return "tanmatsu"; }

int SDLDrv_PCM_Init(int* mixrate, int* numchannels, void*)
{
    // Whatever the settings say.
    *mixrate     = TPK_AUDIO_SAMPLE_RATE / 2;
    *numchannels = 2;
    if (lock == nullptr)
        lock = xSemaphoreCreateRecursiveMutex();
    bl_music_init();
    if (!started)
    {
        esp_err_t const res = tpk_audio_start(fill);
        started             = res == ESP_OK;
        ESP_LOGI(TAG, "%d Hz stereo: %s", TPK_AUDIO_SAMPLE_RATE, esp_err_to_name(res));
    }
    return started ? 0 : -1;
}

void SDLDrv_PCM_Shutdown(void) { SDLDrv_PCM_StopPlayback(); }

int SDLDrv_PCM_BeginPlayback(char* start, int size, int divisions, void (*callback)(void))
{
    xSemaphoreTakeRecursive(lock, portMAX_DELAY);
    buffer         = start;
    buffer_size    = size;
    buffer_count   = divisions;
    // The mixer has set its page to 1 and goes to the next one before it
    // mixes (multivoc.cpp).
    buffer_current = 1 % divisions;
    page_frames    = 0;
    mix            = callback;
    playing        = true;
    xSemaphoreGiveRecursive(lock);
    return 0;
}

void SDLDrv_PCM_StopPlayback(void)
{
    if (lock == nullptr)
        return;
    xSemaphoreTakeRecursive(lock, portMAX_DELAY);
    playing = false;
    xSemaphoreGiveRecursive(lock);
}

void SDLDrv_PCM_Lock(void)
{
    if (lock != nullptr)
        xSemaphoreTakeRecursive(lock, portMAX_DELAY);
}

void SDLDrv_PCM_Unlock(void)
{
    if (lock != nullptr)
        xSemaphoreGiveRecursive(lock);
}
