// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The CD music: Ogg Vorbis files from the card. A track is up to 6.7 MB, so
// it is not read whole. A task of its own reads and decodes ahead into a
// ring of three seconds, and the audio task mixes from the ring: it never
// waits for the card.
//
// stb_vorbis reads through the functions below instead of a FILE: 32 KB at a
// time, aligned for the card, and without the engine's file windows
// (bl_files.c), which belong to the game's own files.
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "bl_tanmatsu.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "tpk_audio.h"

#define RING     (128 * 1024)  // frames: a power of two, 2.97 s
#define CHUNK    2048          // frames decoded at a time
#define START    8192          // frames ready before a track is heard
#define ARENA    (256 * 1024)  // all of the decoder's memory
#define CARD     (32 * 1024)   // bytes read at a time
#define ALIGN    128
#define PRIORITY 3             // below the picture, the sound and the input
#define STACK    8192

static const char TAG[] = "music";

int     __real_open(const char* path, int flags, ...);
int     __real_close(int fd);
ssize_t __real_read(int fd, void* buffer, size_t bytes);
off_t   __real_lseek(int fd, off_t offset, int whence);

// The file that plays. Only the music task uses it.

typedef struct {
    int         fd;
    const char* path;
    int32_t  size, pos;
    int32_t  start, len;  // what `data` holds
    uint8_t* data;
} track_file_t;

static bool load(track_file_t* f)
{
    if (f->pos >= f->start && f->pos < f->start + f->len) {
        return true;
    }
    if (f->pos < 0 || f->pos >= f->size) {
        return false;
    }
    f->start = f->pos & ~(CARD - 1);
    f->len   = 0;
    for (int attempt = 0; attempt < 4; attempt++) {
        if (attempt > 0) {
            // FatFs keeps an error in the open file: open it again. The ring
            // plays on for three seconds.
            ESP_LOGW(TAG, "Read at %ld: errno %d", (long)f->start, errno);
            vTaskDelay(pdMS_TO_TICKS(500));
            if (f->fd >= 0) {
                __real_close(f->fd);
            }
            f->fd = __real_open(f->path, O_RDONLY);
        }
        if (f->fd >= 0 && __real_lseek(f->fd, f->start, SEEK_SET) == f->start) {
            const ssize_t got = __real_read(f->fd, f->data, CARD);
            if (got > 0) {
                f->len = (int32_t)got;
                return f->pos < f->start + f->len;
            }
        }
    }
    ESP_LOGE(TAG, "The card does not read: the track ends");
    return false;
}

static int track_getc(track_file_t* f) { return load(f) ? f->data[f->pos++ - f->start] : EOF; }

static size_t track_read(void* to, size_t bytes, size_t count, track_file_t* f)
{
    uint8_t* out  = to;
    size_t   left = bytes * count;
    while (left > 0 && load(f)) {
        size_t n = (size_t)(f->start + f->len - f->pos);
        if (n > left) {
            n = left;
        }
        memcpy(out, f->data + (f->pos - f->start), n);
        out += n;
        left -= n;
        f->pos += (int32_t)n;
    }
    return bytes == 0 ? 0 : (bytes * count - left) / bytes;
}

static int track_seek(track_file_t* f, long offset, int whence)
{
    const long to = offset + (whence == SEEK_CUR ? f->pos : whence == SEEK_END ? f->size : 0);
    if (to < 0 || to > f->size) {
        return -1;
    }
    f->pos = (int32_t)to;
    return 0;
}

#define FILE               track_file_t
#define fopen(path, mode)  ((void)(path), (track_file_t*)NULL)
#define fclose(f)          ((void)(f))
#define fgetc(f)           track_getc(f)
#define fread(p, b, n, f)  track_read(p, b, n, f)
#define fseek(f, o, w)     track_seek(f, o, w)
#define ftell(f)           ((long)(f)->pos)
#define STB_VORBIS_NO_PUSHDATA_API
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#include "../stb/stb_vorbis.c"
#pragma GCC diagnostic pop
#undef FILE

typedef struct {
    int     fd;  // -1: none
    int32_t size;
    bool    loop;
    char    path[96];
} request_t;

static SemaphoreHandle_t lock;  // for all of this block
static request_t         next = {.fd = -1};
static uint32_t          generation;  // a new number for each start and stop
static uint32_t          head, tail;  // frames written and played, never wrapped
static bool              waiting;     // for START frames
static bool              complete = true;  // no more frames will come
static int               volume = 255;
static uint32_t          underruns;

static int16_t*     ring;
static char*        arena;
static track_file_t file;
static TaskHandle_t task;

static uint32_t decode_us;

static void play_track(const request_t* track, uint32_t mine)
{
    file.fd    = track->fd;
    file.path  = track->path;
    file.size  = track->size;
    file.pos   = 0;
    file.start = 0;
    file.len   = 0;

    const stb_vorbis_alloc memory  = {.alloc_buffer = arena, .alloc_buffer_length_in_bytes = ARENA};
    int                    error   = 0;
    stb_vorbis*            decoder = stb_vorbis_open_file(&file, 0, &error, &memory);
    if (decoder == NULL) {
        ESP_LOGE(TAG, "stb_vorbis error %d", error);
    }
    uint32_t since_start = 0;
    while (decoder != NULL) {
        xSemaphoreTake(lock, portMAX_DELAY);
        const bool     stale = generation != mine;
        const uint32_t at    = head % RING;
        const uint32_t space = RING - (head - tail);
        xSemaphoreGive(lock);
        if (stale) {
            break;
        }
        if (space < CHUNK) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
            continue;
        }
        const uint32_t want = RING - at < CHUNK ? RING - at : CHUNK;
        const int64_t  t0   = esp_timer_get_time();
        const int      got  = stb_vorbis_get_samples_short_interleaved(decoder, 2, ring + 2 * at, 2 * (int)want);
        __atomic_fetch_add(&decode_us, (uint32_t)(esp_timer_get_time() - t0), __ATOMIC_RELAXED);
        if (got <= 0) {
            // An end without a frame since the last start would never stop.
            if (!track->loop || since_start == 0 || !stb_vorbis_seek_start(decoder)) {
                break;
            }
            since_start = 0;
            continue;
        }
        since_start += (uint32_t)got;
        xSemaphoreTake(lock, portMAX_DELAY);
        if (generation == mine) {
            head += (uint32_t)got;
        }
        xSemaphoreGive(lock);
    }
    if (decoder != NULL) {
        stb_vorbis_close(decoder);
    }
    if (file.fd >= 0) {
        __real_close(file.fd);
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    if (generation == mine) {
        complete = true;
    }
    xSemaphoreGive(lock);
}

static void music_task(void* arg)
{
    (void)arg;
    for (;;) {
        xSemaphoreTake(lock, portMAX_DELAY);
        const request_t track = next;
        const uint32_t  mine  = generation;
        next.fd               = -1;
        xSemaphoreGive(lock);
        if (track.fd < 0) {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            continue;
        }
        play_track(&track, mine);
    }
}

// What the task needs, at the first track.
static bool prepare(void)
{
    if (lock == NULL) {
        return false;
    }
    if (ring == NULL) {
        ring = heap_caps_malloc(RING * 2 * sizeof(int16_t), MALLOC_CAP_SPIRAM);
    }
    if (arena == NULL) {
        arena = heap_caps_aligned_alloc(16, ARENA, MALLOC_CAP_SPIRAM);
    }
    if (file.data == NULL) {
        file.data = heap_caps_aligned_alloc(ALIGN, CARD, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA);
    }
    if (ring == NULL || arena == NULL || file.data == NULL) {
        return false;
    }
    return task != NULL || xTaskCreatePinnedToCore(music_task, "bl-music", STACK, NULL, PRIORITY, &task, 1) == pdPASS;
}

// The first page of an Ogg file holds one packet, the Vorbis header.
static bool playable(int fd)
{
    uint8_t   h[64];
    const int packet = 28;
    if (__real_read(fd, h, sizeof(h)) != (ssize_t)sizeof(h) || memcmp(h, "OggS", 4) != 0 || h[26] != 1 ||
        memcmp(h + packet, "\x01vorbis", 7) != 0) {
        ESP_LOGE(TAG, "Not an Ogg Vorbis file");
        return false;
    }
    const int      channels = h[packet + 11];
    const uint32_t rate     = h[packet + 12] | h[packet + 13] << 8 | h[packet + 14] << 16 | (uint32_t)h[packet + 15] << 24;
    if (channels < 1 || channels > 2 || rate != TPK_AUDIO_SAMPLE_RATE) {
        ESP_LOGE(TAG, "%d channels at %lu Hz: only 1 or 2 at %d", channels, (unsigned long)rate, TPK_AUDIO_SAMPLE_RATE);
        return false;
    }
    return true;
}

// Ends what plays; the task closes its file. `track` comes next.
static void change(const request_t* track)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    const int unused = next.fd;
    next             = *track;
    generation++;
    head = tail = 0;
    waiting     = true;
    complete    = track->fd < 0;
    xSemaphoreGive(lock);
    if (unused >= 0) {
        __real_close(unused);
    }
    if (task != NULL) {
        xTaskNotifyGive(task);
    }
}

void bl_music_init(void)
{
    if (lock == NULL) {
        lock = xSemaphoreCreateMutex();
    }
}

bool bl_music_play(const char* name, bool loop)
{
    static const char* const folders[] = {BL_GAME_DIR, BL_GAME_DIR "/music"};
    request_t                track     = {.fd = -1, .loop = loop};
    for (int i = 0; i < 2 && track.fd < 0; i++) {
        if (snprintf(track.path, sizeof(track.path), "%s/%s", folders[i], name) < (int)sizeof(track.path)) {
            track.fd = __real_open(track.path, O_RDONLY);
        }
    }
    const int fd = track.fd;
    if (fd < 0) {
        ESP_LOGW(TAG, "%s is not on the card", name);
        return false;
    }
    const off_t size = __real_lseek(fd, 0, SEEK_END);
    if (size <= 0 || size > INT32_MAX || __real_lseek(fd, 0, SEEK_SET) != 0 || !playable(fd) || !prepare()) {
        ESP_LOGE(TAG, "%s cannot play", name);
        __real_close(fd);
        return false;
    }
    ESP_LOGI(TAG, "%s, %ld bytes%s", name, (long)size, loop ? ", again and again" : "");
    track.size = (int32_t)size;
    change(&track);
    return true;
}

void bl_music_stop(void)
{
    if (lock != NULL && task != NULL) {
        change(&(request_t){.fd = -1});
    }
}

void bl_music_volume(int v)
{
    if (lock != NULL) {
        xSemaphoreTake(lock, portMAX_DELAY);
        volume = v < 0 ? 0 : v > 255 ? 255 : v;
        xSemaphoreGive(lock);
    }
}

void bl_music_mix(int16_t* out, int frames)
{
    if (lock == NULL) {
        return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    uint32_t ready = head - tail;
    if (waiting && (ready >= START || complete)) {
        waiting = false;
    }
    if (!waiting && ready > 0) {
        const int gain = volume + (volume >> 7);  // 256 is the track as it is
        uint32_t  n    = ready < (uint32_t)frames ? ready : (uint32_t)frames;
        while (n > 0) {
            const uint32_t at   = tail % RING;
            const uint32_t part = RING - at < n ? RING - at : n;
            const int16_t* in   = ring + 2 * at;
            for (uint32_t i = 0; i < 2 * part; i++) {
                const int s = out[i] + ((in[i] * gain) >> 8);
                out[i]      = (int16_t)(s > INT16_MAX ? INT16_MAX : s < INT16_MIN ? INT16_MIN : s);
            }
            out += 2 * part;
            tail += part;
            n -= part;
        }
    }
    if (!waiting && !complete && ready < (uint32_t)frames) {
        underruns++;
        waiting = true;
    }
    xSemaphoreGive(lock);
}

uint32_t bl_music_take_us(uint32_t* ready_ms, uint32_t* empty)
{
    const uint32_t us = __atomic_exchange_n(&decode_us, 0, __ATOMIC_RELAXED);
    *ready_ms = *empty = 0;
    if (lock != NULL) {
        xSemaphoreTake(lock, portMAX_DELAY);
        *ready_ms = (head - tail) / (TPK_AUDIO_SAMPLE_RATE / 1000);
        *empty    = underruns;
        xSemaphoreGive(lock);
    }
    return us;
}
