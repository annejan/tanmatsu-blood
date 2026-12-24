// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The few SDL 2 names that NBlood uses outside its SDL layer (mutex.h,
// timer.cpp, config.cpp, build.cpp). The layer itself is port/bl_layer.cpp:
// there is no SDL in this build.

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SDL_MAJOR_VERSION 2
#define SDL_MINOR_VERSION 0
#define SDL_PATCHLEVEL    5

#define SDL_VERSIONNUM(x, y, z)       ((x) * 1000 + (y) * 100 + (z))
#define SDL_COMPILEDVERSION           SDL_VERSIONNUM(SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_PATCHLEVEL)
#define SDL_VERSION_ATLEAST(x, y, z)  (SDL_COMPILEDVERSION >= SDL_VERSIONNUM(x, y, z))

#define SDL_INIT_TIMER          0x00000001u
#define SDL_INIT_AUDIO          0x00000010u
#define SDL_INIT_VIDEO          0x00000020u
#define SDL_INIT_GAMECONTROLLER 0x00002000u

typedef int32_t Sint32;
typedef uint8_t Uint8;

typedef struct SDL_Window SDL_Window;
typedef union SDL_Event SDL_Event;

typedef struct {
    uint32_t format;
    int      w, h;
    int      refresh_rate;
    void*    driverdata;
} SDL_DisplayMode;

// A lock that sleeps when it is taken: the tasks have different priorities,
// so a waiting one must let the holder run.
typedef int SDL_SpinLock;
void SDL_AtomicLock(SDL_SpinLock* lock);
void SDL_AtomicUnlock(SDL_SpinLock* lock);
bool SDL_AtomicTryLock(SDL_SpinLock* lock);

uint64_t SDL_GetPerformanceCounter(void);
uint64_t SDL_GetPerformanceFrequency(void);

int         SDL_Init(uint32_t flags);
int         SDL_InitSubSystem(uint32_t flags);
uint32_t    SDL_WasInit(uint32_t flags);
const char* SDL_GetError(void);
int         SDL_GetDesktopDisplayMode(int display, SDL_DisplayMode* mode);
void        SDL_WarpMouseInWindow(SDL_Window* window, int x, int y);
int         SDL_WaitEvent(SDL_Event* event);
int         SDL_WaitEventTimeout(SDL_Event* event, int timeout);

#ifdef __cplusplus
}
#endif
