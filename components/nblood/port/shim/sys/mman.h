// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Declarations for build/include/mio.hpp, which nothing in this build calls.
#pragma once

#include <stddef.h>
#include <sys/types.h>

#define PROT_READ  1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_FAILED ((void*)-1)
#define MS_SYNC    4

#ifdef __cplusplus
extern "C" {
#endif
void* mmap(void* addr, size_t length, int prot, int flags, int fd, off_t offset);
int   munmap(void* addr, size_t length);
int   msync(void* addr, size_t length, int flags);
#ifdef __cplusplus
}
#endif
