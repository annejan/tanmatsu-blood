// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The engine's files (-Wl,--wrap, ../CMakeLists.txt).
//
// - ESP-IDF has no current folder: a name without a leading slash is in the
//   game's folder.
// - The engine looks for a loose file before it takes a resource from its
//   archive, for every sound too (resource.cpp, Lookup()): four searches
//   through the folder on the card. The names in the folder are kept in RAM.
// - The SD controller reads whole sectors straight into a buffer only when
//   it starts on a cache line; for any other buffer the driver copies 2 KB
//   at a time. Reads go through aligned windows, with some read ahead: the
//   engine reads a header in fields and a tile file tile by tile.

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "bl_tanmatsu.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sdmmc_cmd.h"
#include "tpk_crashlog.h"

int     __real_open(const char* path, int flags, ...);
int     __real_close(int fd);
ssize_t __real_read(int fd, void* buffer, size_t bytes);
off_t   __real_lseek(int fd, off_t offset, int whence);
FILE*   __real_fopen(const char* path, const char* mode);
DIR*    __real_opendir(const char* path);
int     __real_stat(const char* path, struct stat* st);
int     __real_access(const char* path, int mode);
int     __real_unlink(const char* path);
int     __real_rename(const char* from, const char* to);
int     __real_mkdir(const char* path, mode_t mode);

static const char TAG[] = "files";

static StaticSemaphore_t lock_buffer;
static SemaphoreHandle_t lock;

// Statistics for the heartbeat
static uint32_t stat_reads, stat_bytes, stat_us;

void bl_files_take_stats(uint32_t* reads, uint32_t* bytes, uint32_t* us)
{
    *reads     = stat_reads;
    *bytes     = stat_bytes;
    *us        = stat_us;
    stat_reads = stat_bytes = stat_us = 0;
}

// The names in the game's folder, in capitals, one after the other. NULL:
// not read yet, or something in the folder changed.
static char*  names;
static size_t names_len, names_size;

static bool add_name(const char* name)
{
    const size_t len = strlen(name) + 1;
    if (names_len + len + 1 > names_size) {
        const size_t size = names_size == 0 ? 4096 : names_size * 2;
        char*        more = heap_caps_realloc(names, size, MALLOC_CAP_SPIRAM);
        if (more == NULL) {
            return false;
        }
        names      = more;
        names_size = size;
    }
    memcpy(names + names_len, name, len);
    names_len += len;
    names[names_len] = 0;
    return true;
}

static void forget_names(void)
{
    if (lock == NULL) {
        return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    heap_caps_free(names);
    names     = NULL;
    names_len = names_size = 0;
    xSemaphoreGive(lock);
}

// True when `path` (as resolve() made it) is surely not there.
static bool known_missing(const char* path)
{
    const size_t dir = sizeof(BL_GAME_DIR);  // with the slash after it
    if (lock == NULL || strncasecmp(path, BL_GAME_DIR "/", dir) != 0) {
        return false;
    }
    const char* name = path + dir;
    if (name[0] == 0) {
        return false;
    }
    // Of a name in a folder below: is that folder there?
    const char*  slash = strchr(name, '/');
    const size_t len   = slash != NULL ? (size_t)(slash - name) : strlen(name);

    bool missing = true;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (names == NULL) {
        DIR* folder = __real_opendir(BL_GAME_DIR);
        if (folder != NULL) {
            struct dirent* entry;
            while ((entry = readdir(folder)) != NULL && add_name(entry->d_name)) {
            }
            if (entry != NULL) {  // no memory for all of them
                heap_caps_free(names);
                names = NULL;
            }
            closedir(folder);
        }
    }
    if (names == NULL) {
        missing = false;
    } else {
        for (const char* p = names; *p != 0; p += strlen(p) + 1) {
            if (strncasecmp(p, name, len) == 0 && p[len] == 0) {
                missing = false;
                break;
            }
        }
    }
    xSemaphoreGive(lock);
    return missing;
}

// Where `path` is on the card.
static const char* resolve(const char* path, char* out, size_t size)
{
    if (lock == NULL || path == NULL) {
        return path;
    }
    if (path[0] != '/') {
        while (path[0] == '.' && path[1] == '/') {
            path += 2;
            while (path[0] == '/') {
                path++;
            }
        }
        if (path[0] == '.' && path[1] == 0) {
            path++;
        }
        snprintf(out, size, path[0] != 0 ? BL_GAME_DIR "/%s" : BL_GAME_DIR, path);
    } else {
        strlcpy(out, path, size);
    }
    // FAT does not take a slash at the end.
    size_t len = strlen(out);
    while (len > 1 && out[len - 1] == '/') {
        out[--len] = 0;
    }
    return out;
}

// Windows on the open files

#define ALIGN       128
#define SECTOR      512
#define WINDOW      (32 * 1024)
#define WINDOW_JUMP (8 * 1024)  // read this much after a jump
#define WINDOWS     8
#define MAX_FD      64

typedef struct {
    uint8_t* data;
    int      fd;     // -1: free
    int32_t  start;  // of the file, a whole sector
    int32_t  len;
    uint32_t used;   // for the oldest
} window_t;

typedef struct {
    bool    managed;
    int32_t pos, size;
    int32_t file_pos;  // where the real file is
    int32_t next;      // the end of the last fill: reading on gets more ahead
} file_t;

static window_t windows[WINDOWS];
static file_t   files[MAX_FD];
static uint32_t use_clock;

void bl_files_start(void)
{
    lock = xSemaphoreCreateMutexStatic(&lock_buffer);
    for (int i = 0; i < WINDOWS; i++) {
        windows[i].fd   = -1;
        windows[i].data = heap_caps_aligned_alloc(ALIGN, WINDOW, MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA);
        if (windows[i].data == NULL) {
            ESP_LOGE(TAG, "No memory for the read windows");
        }
    }
}

static window_t* window_of(int fd)
{
    window_t* oldest = NULL;
    for (int i = 0; i < WINDOWS; i++) {
        window_t* w = &windows[i];
        if (w->data == NULL) {
            continue;
        }
        if (w->fd == fd) {
            w->used = ++use_clock;
            return w;
        }
        if (oldest == NULL || w->used < oldest->used) {
            oldest = w;
        }
    }
    if (oldest != NULL) {
        oldest->fd   = fd;
        oldest->len  = 0;
        oldest->used = ++use_clock;
    }
    return oldest;
}

static ssize_t managed_read(int fd, file_t* f, uint8_t* out, size_t bytes)
{
    size_t done = 0;
    while (done < bytes && f->pos < f->size) {
        window_t* w = window_of(fd);
        if (w == NULL) {
            errno = ENOMEM;
            return -1;
        }
        if (f->pos < w->start || f->pos >= w->start + w->len) {
            const int32_t start = f->pos & ~(SECTOR - 1);
            const int32_t want  = f->pos - start + (int32_t)(bytes - done);
            int32_t       len   = start == f->next || want > WINDOW_JUMP ? WINDOW : WINDOW_JUMP;
            if (start != f->file_pos && __real_lseek(fd, start, SEEK_SET) != start) {
                return -1;
            }
            w->len              = 0;
            const int64_t t0    = esp_timer_get_time();
            const ssize_t got   = __real_read(fd, w->data, (size_t)len);
            const int     error = errno;
            stat_us += (uint32_t)(esp_timer_get_time() - t0);
            stat_reads++;
            tpk_crashlog_progress();
            if (got <= 0) {
                f->file_pos = -1;
                ESP_LOGE(TAG, "Read of %d bytes at %d failed: %d, errno %d", (int)len, (int)start, (int)got, error);
                errno = error;
                return done > 0 ? (ssize_t)done : got;
            }
            stat_bytes += (uint32_t)got;
            w->start    = start;
            w->len      = (int32_t)got;
            f->file_pos = f->next = start + (int32_t)got;
            if (f->pos >= w->start + w->len) {
                break;
            }
        }
        size_t n = (size_t)(w->start + w->len - f->pos);
        if (n > bytes - done) {
            n = bytes - done;
        }
        memcpy(out + done, w->data + (f->pos - w->start), n);
        done += n;
        f->pos += (int32_t)n;
    }
    return (ssize_t)done;
}

static file_t* managed(int fd)
{
    return fd >= 0 && fd < MAX_FD && files[fd].managed ? &files[fd] : NULL;
}

int __wrap_open(const char* path, int flags, ...)
{
    char where[300];
    path                = resolve(path, where, sizeof(where));
    const bool for_read = (flags & O_ACCMODE) == O_RDONLY && !(flags & O_CREAT);
    if (for_read && known_missing(path)) {
        errno = ENOENT;
        return -1;
    }
    const int fd = __real_open(path, flags, 0666);
    if (fd < 0) {
        return fd;
    }
    if (flags & O_CREAT) {
        forget_names();
    }
    if (for_read && lock != NULL && fd < MAX_FD && strncmp(path, BL_SD_MOUNT "/", sizeof(BL_SD_MOUNT)) == 0) {
        struct stat st;
        if (__real_stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
            xSemaphoreTake(lock, portMAX_DELAY);
            files[fd] = (file_t){.managed = true, .size = (int32_t)st.st_size};
            xSemaphoreGive(lock);
        }
    }
    return fd;
}

int __wrap_close(int fd)
{
    if (managed(fd) != NULL) {
        xSemaphoreTake(lock, portMAX_DELAY);
        files[fd].managed = false;
        for (int i = 0; i < WINDOWS; i++) {
            if (windows[i].fd == fd) {
                windows[i].fd   = -1;
                windows[i].used = 0;
            }
        }
        xSemaphoreGive(lock);
    }
    return __real_close(fd);
}

ssize_t __wrap_read(int fd, void* buffer, size_t bytes)
{
    file_t* f = managed(fd);
    if (f == NULL) {
        return __real_read(fd, buffer, bytes);
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    const ssize_t got = managed_read(fd, f, buffer, bytes);
    xSemaphoreGive(lock);
    return got;
}

off_t __wrap_lseek(int fd, off_t offset, int whence)
{
    file_t* f = managed(fd);
    if (f == NULL) {
        return __real_lseek(fd, offset, whence);
    }
    const int32_t pos = (int32_t)offset + (whence == SEEK_CUR ? f->pos : whence == SEEK_END ? f->size : 0);
    if (pos < 0) {
        errno = EINVAL;
        return -1;
    }
    f->pos = pos;
    return pos;
}

FILE* __wrap_fopen(const char* path, const char* mode)
{
    char where[300];
    path = resolve(path, where, sizeof(where));
    if (mode[0] == 'r' && known_missing(path)) {
        errno = ENOENT;
        return NULL;
    }
    FILE* f = __real_fopen(path, mode);
    if (f != NULL && mode[0] != 'r') {
        forget_names();
    }
    return f;
}

DIR* __wrap_opendir(const char* path)
{
    char where[300];
    path = resolve(path, where, sizeof(where));
    if (known_missing(path)) {
        errno = ENOENT;
        return NULL;
    }
    return __real_opendir(path);
}

int __wrap_stat(const char* path, struct stat* st)
{
    char where[300];
    path = resolve(path, where, sizeof(where));
    if (known_missing(path)) {
        errno = ENOENT;
        return -1;
    }
    // FAT's stat() does not know the folder that the card is mounted on.
    if (strcmp(path, BL_SD_MOUNT) == 0) {
        memset(st, 0, sizeof(*st));
        st->st_mode = S_IFDIR | 0777;
        return 0;
    }
    return __real_stat(path, st);
}

int __wrap_access(const char* path, int mode)
{
    struct stat st;
    (void)mode;
    return __wrap_stat(path, &st);
}

int __wrap_unlink(const char* path)
{
    char      where[300];
    const int res = __real_unlink(resolve(path, where, sizeof(where)));
    forget_names();
    return res;
}

int __wrap_rename(const char* from, const char* to)
{
    char      where_from[300], where_to[300];
    from = resolve(from, where_from, sizeof(where_from));
    to   = resolve(to, where_to, sizeof(where_to));
    // FAT does not rename onto a file that is there; the engine expects it
    // for its saved games (loadsave.cpp).
    struct stat st;
    if (__real_stat(from, &st) == 0 && strcasecmp(from, to) != 0) {
        __real_unlink(to);
    }
    const int res = __real_rename(from, to);
    forget_names();
    return res;
}

int __wrap_mkdir(const char* path, mode_t mode)
{
    char      where[300];
    const int res = __real_mkdir(resolve(path, where, sizeof(where)), mode);
    forget_names();
    return res;
}

// FatFs keeps an error in the file: after one failed read, a file that stays
// open cannot be read any more. So try again below it.

#define SD_TRIES 5

esp_err_t __real_sdmmc_read_sectors(sdmmc_card_t* card, void* out, size_t start, size_t count);
esp_err_t __real_sdmmc_write_sectors(sdmmc_card_t* card, const void* in, size_t start, size_t count);

// A card that stalls gets one attempt: the other task's file access gives up
// after 10 s (CONFIG_FATFS_TIMEOUT_MS).
#define SD_TIME_US 3000000

static bool sd_again(esp_err_t err, int* attempt, int64_t since, const char* what, size_t start, size_t count)
{
    if (err == ESP_OK || err == ESP_ERR_INVALID_ARG || err == ESP_ERR_INVALID_SIZE || *attempt >= SD_TRIES ||
        esp_timer_get_time() - since > SD_TIME_US) {
        return false;
    }
    ESP_LOGW(TAG, "SD %s of %u sectors at %u: %s, attempt %d", what, (unsigned)count, (unsigned)start, esp_err_to_name(err),
             *attempt);
    vTaskDelay(pdMS_TO_TICKS(5 << (2 * (*attempt - 1))));
    ++*attempt;
    return true;
}

esp_err_t __wrap_sdmmc_read_sectors(sdmmc_card_t* card, void* out, size_t start, size_t count)
{
    const int64_t since = esp_timer_get_time();
    esp_err_t     err;
    int           attempt = 1;
    do {
        err = __real_sdmmc_read_sectors(card, out, start, count);
    } while (sd_again(err, &attempt, since, "read", start, count));
    return err;
}

esp_err_t __wrap_sdmmc_write_sectors(sdmmc_card_t* card, const void* in, size_t start, size_t count)
{
    const int64_t since = esp_timer_get_time();
    esp_err_t     err;
    int           attempt = 1;
    do {
        err = __real_sdmmc_write_sectors(card, in, start, count);
    } while (sd_again(err, &attempt, since, "write", start, count));
    return err;
}

// fflush(NULL) should flush every open file. The C library here (picolibc)
// has no list of them and reads through the null pointer. The engine calls it
// when it has written its settings and before it shows an error.
int __real_fflush(FILE* f);

int __wrap_fflush(FILE* f) { return __real_fflush(f != NULL ? f : stdout); }
