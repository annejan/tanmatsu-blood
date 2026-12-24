// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Names of the parts that this build leaves out: network play
// (build/src/mmulti.cpp), Steam (communityapi.cpp), user accounts.

#include "compat.h"
#include "build.h"
#include "communityapi.h"
#include "mmulti.h"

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
}
