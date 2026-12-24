// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// port/bl_music.c on a PC (run.sh). Two tests:
//   musictest whole <name> <out.raw>   plays a track once, for a comparison
//                                      with another decoder
//   musictest loop <name> [n]          a track over its end; each nth read fails
//   musictest storm <seconds>          starts, stops and volumes from one
//                                      thread, the mixer in another
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include "bl_tanmatsu.h"
#include "fake.h"

_Thread_local fake_task_t* fake_self;
typedef struct {
    void (*f)(void*);
    fake_task_t* t;
} start_t;

static void* run(void* p)
{
    start_t s = *(start_t*)p;
    free(p);
    fake_self = s.t;
    s.f(NULL);
    return NULL;
}
int xTaskCreatePinnedToCore(void (*f)(void*), const char* n, int s, void* a, int p, TaskHandle_t* h, int c)
{
    (void)n, (void)s, (void)a, (void)p, (void)c;
    fake_task_t* t = calloc(1, sizeof(*t));
    pthread_mutex_init(&t->m, NULL);
    pthread_cond_init(&t->c, NULL);
    *h            = t;
    start_t* args = malloc(sizeof(*args));
    *args         = (start_t){f, t};
    pthread_t thread;
    return pthread_create(&thread, NULL, run, args) == 0;
}
void xTaskNotifyGive(TaskHandle_t t)
{
    pthread_mutex_lock(&t->m);
    t->n++;
    pthread_cond_signal(&t->c);
    pthread_mutex_unlock(&t->m);
}
uint32_t ulTaskNotifyTake(int clear, uint32_t ms)
{
    (void)clear;
    fake_task_t* t = fake_self;
    // A tenth of the time: the test plays faster than the badge.
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_nsec += ms == portMAX_DELAY ? 0 : (long)ms * 100000;
    until.tv_sec += until.tv_nsec / 1000000000;
    until.tv_nsec %= 1000000000;
    pthread_mutex_lock(&t->m);
    while (t->n == 0) {
        if (ms == portMAX_DELAY) {
            pthread_cond_wait(&t->c, &t->m);
        } else if (pthread_cond_timedwait(&t->c, &t->m, &until) != 0) {
            break;
        }
    }
    const uint32_t n = t->n;
    t->n             = 0;
    pthread_mutex_unlock(&t->m);
    return n;
}

static int         opened, closed;
static _Atomic int bad_fd = -1;
int        __real_open(const char* path, int flags, ...)
{
    bad_fd       = -1;
    const int fd = open(path + sizeof(BL_SD_MOUNT), flags);  // from the work folder
    if (fd >= 0) {
        __atomic_fetch_add(&opened, 1, __ATOMIC_RELAXED);
    }
    return fd;
}
int __real_close(int fd)
{
    __atomic_fetch_add(&closed, 1, __ATOMIC_RELAXED);
    return close(fd);
}
// Each `bad_every`th read of 32 KB fails, and so does everything with that
// file until it is opened again, as with FatFs.
static int bad_every, reads;
ssize_t    __real_read(int fd, void* b, size_t n)
{
    if (bad_every && n > 1000 && ++reads % bad_every == 0) {
        bad_fd = fd;
    }
    return fd == bad_fd ? -1 : read(fd, b, n);
}
off_t __real_lseek(int fd, off_t o, int w) { return fd == bad_fd ? -1 : lseek(fd, o, w); }

static _Atomic bool stop;
static void*         mixer(void* arg)
{
    (void)arg;
    int16_t block[2 * 512];
    while (!stop) {
        memset(block, 0, sizeof(block));
        bl_music_mix(block, 512);
        usleep(200);
    }
    return NULL;
}

int main(int argc, char** argv)
{
    bl_music_init();
    if (argc == 4 && strcmp(argv[1], "whole") == 0) {
        FILE*   out = fopen(argv[3], "wb");
        int16_t block[2 * 512];
        if (!bl_music_play(argv[2], false)) {
            return 1;
        }
        for (;;) {
            uint32_t ms, empty;
            for (int i = 0; i < 100; i++) {  // wait for a full ring, or the end
                bl_music_take_us(&ms, &empty);
                if (ms > 500) {
                    break;
                }
                usleep(1000);
            }
            memset(block, 0, sizeof(block));
            bl_music_mix(block, 512);
            if (ms == 0) {
                break;
            }
            fwrite(block, 4, 512, out);
        }
        fclose(out);
    } else if (argc >= 3 && strcmp(argv[1], "loop") == 0) {
        bad_every = argc > 3 ? atoi(argv[3]) : 0;
        // Every frame counted: the ring must go on after the end.
        int16_t  block[2 * 512];
        uint32_t ms, empty;
        long     silent = 0, blocks = 0;
        if (!bl_music_play(argv[2], true)) {
            return 1;
        }
        for (; blocks < 44100L * 300 / 512; blocks++) {
            for (int i = 0; i < 2000; i++) {
                bl_music_take_us(&ms, &empty);
                if (ms > 500) {
                    break;
                }
                usleep(100);
            }
            memset(block, 0, sizeof(block));
            bl_music_mix(block, 512);
            silent += ms <= 500;
        }
        printf("300 s of a loop: %ld blocks without music, ran empty %u times\n", silent, (unsigned)empty);
        return silent != 0 || empty != 0;
    } else if (argc == 3 && strcmp(argv[1], "storm") == 0) {
        pthread_t t;
        pthread_create(&t, NULL, mixer, NULL);
        srand(1);
        const int64_t end = esp_timer_get_time() + atoi(argv[2]) * 1000000LL;
        int           n   = 0;
        while (esp_timer_get_time() < end) {
            char name[20];
            snprintf(name, sizeof(name), "blood%02d.ogg", rand() % 10);
            const int what = rand() % 6;
            if (what < 4) {
                bl_music_play(name, rand() & 1);
            } else if (what == 4) {
                bl_music_stop();
            } else {
                bl_music_volume(rand() % 256);
            }
            usleep((useconds_t)(rand() % 4 == 0 ? rand() % 60000 : rand() % 300));
            n++;
        }
        bl_music_stop();
        usleep(200000);
        stop = true;
        pthread_join(t, NULL);
        printf("%d calls, %d files opened, %d closed\n", n, opened, closed);
        return opened != closed || opened == 0;
    } else {
        return 2;
    }
    return 0;
}
