// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Names of the parts that this build leaves out: network play
// (build/src/mmulti.cpp), Steam (communityapi.cpp), user accounts, sound
// fonts (audiolib/src/driver_sf2.cpp) and the revision (build/src/rev.cpp).

#include "compat.h"
#include "build.h"
#include "common.h"
#include "communityapi.h"
#include "driver_sf2.h"
#include "mmulti.h"
#include "music.h"

#include <pwd.h>

int  myconnectindex, numplayers, networkmode;
int  connecthead, connectpoint2[MAXMULTIPLAYERS];
char syncstate;

extern "C" {
void communityapiInit(void) {}
void communityapiShutdown(void) {}
void communityapiRunCallbacks(void) {}
bool communityapiEnabled(void) { return false; }
void communityapiUnlockAchievement(char const*) {}
void communityapiSetStat(char const*, int32_t) {}
void communityapiResetStats(void) {}
void communityapiSetRichPresence(char const*, char const*) {}

struct passwd* getpwuid(uid_t) { return nullptr; }
uid_t          getuid(void) { return 0; }

extern const char* s_buildRev;
extern const char* s_buildTimestamp;
const char*        s_buildRev       = "r14397 Tanmatsu";
const char*        s_buildTimestamp = "";
}

char SF2_BankFile[BMAX_PATH];
int  SF2_EffectSampleBlockSize = 16;

int         SF2Drv_GetError(void) { return SF2_Error; }
const char* SF2Drv_ErrorString(int) { return "This build has no sound fonts."; }
int         SF2Drv_MIDI_Init(midifuncs*) { return SF2_Error; }
void        SF2Drv_MIDI_Shutdown(void) {}
int         SF2Drv_MIDI_StartPlayback(void) { return SF2_Error; }
void        SF2Drv_MIDI_HaltPlayback(void) {}
void        SF2Drv_MIDI_SetTempo(int, int) {}
void        SF2Drv_MIDI_Service(void) {}
