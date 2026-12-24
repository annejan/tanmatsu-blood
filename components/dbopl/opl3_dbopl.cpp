// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The three functions of NBlood's opl3.cpp that its AdLib driver calls
// (audiolib/src/driver_adlib.cpp), on the DOSBox OPL emulator. The driver
// has one chip: its opl3_chip is not used.

#include <new>
#include <stdint.h>

#include "dosbox/dbopl.h"
#include "esp_heap_caps.h"

// The driver asks for one frame at a time. A register write is up to this
// many frames late: 0.7 ms at 22050 Hz.
#define BLOCK 16

static DBOPL::Handler* opl;
static int16_t         ready[BLOCK * 2];
static int             position = BLOCK;
static int32_t         offset[2];  // the mean of each side, 12 more bits

extern "C" void OPL3_Reset(void*, uint32_t rate)
{
    if (opl == nullptr)
    {
        // Read for every sample: internal RAM.
        void* memory = heap_caps_malloc(sizeof(DBOPL::Handler), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (memory == nullptr)
            memory = heap_caps_malloc(sizeof(DBOPL::Handler), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (memory == nullptr)
            return;
        opl = new (memory) DBOPL::Handler;
    }
    else
    {
        opl->~Handler();
        new (opl) DBOPL::Handler;
    }
    // The first call makes the tables: a part of a second.
    opl->Init(rate);
    opl->WriteReg(0x105, 1);
    position = BLOCK;
}

extern "C" void OPL3_WriteRegBuffered(void*, uint16_t reg, uint8_t value)
{
    if (opl == nullptr)
        return;
    uint8_t const low = reg & 0xff;
    // Nuked OPL3's own registers for stereo: a pan for each voice, and the
    // bit in register 0x105 that turns them on.
    if (low >= 0xd0 && low <= 0xd8)
        opl->WritePan((reg & 0x100) | (0xc0 + (reg & 15)), value >> 1);
    else
        opl->WriteReg(reg, reg == 0x105 ? 1 : value);
}

extern "C" void OPL3_GenerateResampled(void*, int16_t* out)
{
    if (opl == nullptr)
    {
        out[0] = out[1] = 0;
        return;
    }
    if (position == BLOCK)
    {
        Bit32s mixed[BLOCK * 2];
        Bitu   frames = BLOCK;
        opl->GenerateArr(mixed, &frames);
        for (int i = 0; i < BLOCK * 2; ++i)
        {
            // Some of the game's instruments have a large constant part. It
            // takes room and clicks at the start and the end of a song.
            int32_t& mean = offset[i & 1];
            int32_t  s    = mixed[i] - (mean >> 12);
            mean += s;
            ready[i] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
        }
        position = 0;
    }
    out[0] = ready[position * 2];
    out[1] = ready[position * 2 + 1];
    ++position;
}
