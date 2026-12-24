// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The engine's allocator, in place of build/include/smmalloc.h (compat.h
// includes this file, ../CMakeLists.txt). smmalloc takes one block of 16 MB
// for its eight size classes at the start, and keeps thread-local caches,
// which ESP-IDF copies onto the stack of every task.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <initializer_list>
#include <memory>
#include <stddef.h>
#include <stdint.h>

extern "C" {
void* bl_malloc(size_t bytes, size_t alignment);
void* bl_realloc(void* p, size_t bytes);
void  bl_free(void* p);
// For the engine's small tables: internal RAM while there is enough.
void* bl_fast_realloc(void* p, size_t bytes);
}

namespace sm
{
class Allocator;
}
typedef sm::Allocator* sm_allocator;

#define SMM_MAX_BUCKET_COUNT 8
#define _sm_allocator_create(count, bytes) nullptr
#define _sm_allocator_thread_cache_create(...) ((void)0)
#define _sm_allocator_thread_cache_destroy(heap) ((void)0)
#define _sm_allocator_destroy(heap) ((void)0)

static inline void* _sm_malloc(sm_allocator, size_t bytes, size_t alignment) { return bl_malloc(bytes, alignment); }
static inline void* _sm_realloc(sm_allocator, void* p, size_t bytes, size_t) { return bl_realloc(p, bytes); }
static inline void  _sm_free(sm_allocator, void* p) { bl_free(p); }
