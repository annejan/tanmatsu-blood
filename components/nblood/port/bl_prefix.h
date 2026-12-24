// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Force-included in front of every engine file (../CMakeLists.txt).

#pragma once

// This compiler's int32_t is long. The engine mixes int and int32_t in
// templates (min, max, clamp) and in pointers, as on a PC, where both are
// int. The size is the same. It must come before any system header.
#undef __INT32_TYPE__
#undef __UINT32_TYPE__
#undef __INT_LEAST32_TYPE__
#undef __UINT_LEAST32_TYPE__
#define __INT32_TYPE__        int
#define __UINT32_TYPE__       unsigned int
#define __INT_LEAST32_TYPE__  int
#define __UINT_LEAST32_TYPE__ unsigned int

// compat.h knows the byte order of the systems that it was written for.
#define B_LITTLE_ENDIAN 1
#define B_BIG_ENDIAN    0

// The chip's ROM has a miniz of its own, and the linker takes the ROM's
// functions before the ones that the engine brings.
#define mz_adler32                                bl_mz_adler32
#define mz_free                                   bl_mz_free
#define tdefl_compress                            bl_tdefl_compress
#define tdefl_compress_buffer                     bl_tdefl_compress_buffer
#define tdefl_compress_mem_to_heap                bl_tdefl_compress_mem_to_heap
#define tdefl_compress_mem_to_mem                 bl_tdefl_compress_mem_to_mem
#define tdefl_compress_mem_to_output              bl_tdefl_compress_mem_to_output
#define tdefl_get_adler32                         bl_tdefl_get_adler32
#define tdefl_get_prev_return_status              bl_tdefl_get_prev_return_status
#define tdefl_init                                bl_tdefl_init
#define tdefl_write_image_to_png_file_in_memory   bl_tdefl_write_image_to_png_file_in_memory
#define tdefl_write_image_to_png_file_in_memory_ex bl_tdefl_write_image_to_png_file_in_memory_ex
#define tinfl_decompress                          bl_tinfl_decompress
#define tinfl_decompress_mem_to_callback          bl_tinfl_decompress_mem_to_callback
#define tinfl_decompress_mem_to_heap              bl_tinfl_decompress_mem_to_heap
#define tinfl_decompress_mem_to_mem               bl_tinfl_decompress_mem_to_mem
