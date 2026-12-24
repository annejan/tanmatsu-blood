// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// All memory that the engine asks for comes from PSRAM. The resource
// directory alone is 7300 blocks of a few bytes (resource.cpp, Init()),
// which malloc() would take from internal RAM.

#include "bl_alloc.h"

#include <new>

#include "bl_tanmatsu.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#define PSRAM (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

extern "C" void* bl_malloc(size_t bytes, size_t alignment)
{
    if (bytes == 0)
        bytes = 1;
    if (alignment > 8)
        return heap_caps_aligned_alloc(alignment, bytes, PSRAM);
    return heap_caps_malloc(bytes, PSRAM);
}

extern "C" void* bl_realloc(void* p, size_t bytes)
{
    if (p != nullptr && bytes == 0)
    {
        heap_caps_free(p);
        return nullptr;
    }
    return heap_caps_realloc(p, bytes == 0 ? 1 : bytes, PSRAM);
}

extern "C" void bl_free(void* p) { heap_caps_free(p); }

#define FAST_BYTES    10240         // the largest table that goes to internal RAM
#define FAST_RESERVE (96 * 1024)    // to leave for the system

extern "C" void* bl_fast_realloc(void* p, size_t bytes)
{
    if (bytes <= FAST_BYTES && heap_caps_get_free_size(MALLOC_CAP_INTERNAL) > FAST_RESERVE + bytes)
    {
        void* const fast = heap_caps_realloc(p, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (fast != nullptr)
            return fast;
    }
    void* const slow = bl_realloc(p, bytes);
    if (slow == nullptr)
        bl_tanmatsu_fatal("The game ran out of memory.");
    return slow;
}

// The resource cache (resource.cpp, Alloc()) gives its oldest entries back
// when this says no: when less than the reserve would stay free.
#define RESERVE (1536 * 1024)

extern "C" void* bl_resource_alloc(int bytes, bool last_try)
{
    if (!last_try && heap_caps_get_free_size(MALLOC_CAP_SPIRAM) < (size_t)bytes + RESERVE)
        return nullptr;
    return heap_caps_malloc(bytes, PSRAM);
}

// operator new for the whole program: the C++ code here is the engine.
static void* new_block(size_t bytes, size_t alignment)
{
    void* const p = bl_malloc(bytes, alignment);
    if (p == nullptr)
    {
        ESP_LOGE("memory", "new: no room for %u bytes, PSRAM %u free", (unsigned)bytes,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        bl_tanmatsu_fatal("The game ran out of memory.");
    }
    return p;
}

void* operator new(size_t bytes) { return new_block(bytes, 8); }
void* operator new[](size_t bytes) { return new_block(bytes, 8); }
void* operator new(size_t bytes, std::nothrow_t const&) noexcept { return bl_malloc(bytes, 8); }
void* operator new[](size_t bytes, std::nothrow_t const&) noexcept { return bl_malloc(bytes, 8); }
void  operator delete(void* p) noexcept { heap_caps_free(p); }
void  operator delete[](void* p) noexcept { heap_caps_free(p); }
void  operator delete(void* p, size_t) noexcept { heap_caps_free(p); }
void  operator delete[](void* p, size_t) noexcept { heap_caps_free(p); }
