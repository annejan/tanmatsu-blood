// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <stdint.h>
extern "C" int64_t test_now(void);
#define esp_timer_get_time test_now
