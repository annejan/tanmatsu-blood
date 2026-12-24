// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The engine's log, in place of build/src/loguru.cpp (signals, files,
// stack traces, std::thread). A line goes to ESP_LOG, which the log on the
// card follows, and to the engine's own console.

#include "compat.h"
#include "log.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bl_tanmatsu.h"
#include "esp_log.h"

namespace loguru
{
Verbosity g_stderr_verbosity   = Verbosity_0;
bool      g_colorlogtostderr   = false;
unsigned  g_flush_interval_ms  = 0;
bool      g_preamble_header    = false;
bool      g_preamble           = false;
Verbosity g_internal_verbosity = Verbosity_0;
bool      g_preamble_date      = false;
bool      g_preamble_time      = false;
bool      g_preamble_uptime    = false;
bool      g_preamble_thread    = false;
bool      g_preamble_file      = false;
bool      g_preamble_verbose   = false;
bool      g_preamble_pipe      = false;

static log_handler_t   handler;
static void*           handler_data;
static fatal_handler_t fatal;

// Level 0 and the engine's own subjects (LOG_ENGINE and up); not the debug
// lines.
Verbosity current_verbosity_cutoff() { return LOG_ENGINE_MAX; }

Text::~Text() { free(_str); }

static void write_line(Verbosity verbosity, const char* file, unsigned line, const char* prefix, const char* text)
{
    // Colours for the console: "^07" and the like.
    char plain[256];
    int  n = 0;
    for (const char* p = text; *p && n < (int)sizeof(plain) - 1; p++)
    {
        if (*p == '^' && p[1] >= '0' && p[1] <= '9')
        {
            p++;
            if (p[1] >= '0' && p[1] <= '9')
                p++;
            continue;
        }
        if (*p != '\n' && *p != '\r')
            plain[n++] = *p;
    }
    plain[n] = 0;
    if (verbosity <= Verbosity_ERROR)
        ESP_LOGE("nblood", "%s%s", prefix, plain);
    else if (verbosity == Verbosity_WARNING)
        ESP_LOGW("nblood", "%s%s", prefix, plain);
    else
        ESP_LOGI("nblood", "%s%s", prefix, plain);

    Message const message = {verbosity, file, line, "", "", prefix, text};
    if (handler != nullptr)
        handler(handler_data, message);
    if (verbosity == Verbosity_FATAL)
    {
        ESP_LOGE("nblood", "At %s:%u", file, line);
        bl_tanmatsu_fatal(plain);
    }
}

void vlog(Verbosity verbosity, const char* file, unsigned line, const char* format, va_list va)
{
    char text[512];
    vsnprintf(text, sizeof(text), format, va);
    write_line(verbosity, file, line, "", text);
}

void log(Verbosity verbosity, const char* file, unsigned line, const char* format, ...)
{
    va_list va;
    va_start(va, format);
    vlog(verbosity, file, line, format, va);
    va_end(va);
}

void raw_log(Verbosity verbosity, const char* file, unsigned line, const char* format, ...)
{
    va_list va;
    va_start(va, format);
    vlog(verbosity, file, line, format, va);
    va_end(va);
}

void log_and_abort(int, const char* expr, const char* file, unsigned line, const char* format, ...)
{
    char    text[512];
    va_list va;
    va_start(va, format);
    vsnprintf(text, sizeof(text), format, va);
    va_end(va);
    write_line(Verbosity_FATAL, file, line, expr, text);
    abort();
}

void log_and_abort(int, const char* expr, const char* file, unsigned line)
{
    write_line(Verbosity_FATAL, file, line, expr, " ");
    abort();
}

void init(int&, char*[], const Options&) {}
void shutdown() {}
void set_thread_name(const char*) {}
void set_fatal_handler(fatal_handler_t h) { fatal = h; }
void set_verbosity_to_name_callback(verbosity_to_name_t) {}
void add_callback(const char*, log_handler_t callback, void* user_data, Verbosity, close_handler_t, flush_handler_t)
{
    handler      = callback;
    handler_data = user_data;
}
bool remove_callback(const char*)
{
    handler = nullptr;
    return true;
}
bool add_file(const char*, FileMode, Verbosity) { return true; }
}  // namespace loguru
