// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The Build engine's platform layer for the Tanmatsu, in place of
// source/build/src/sdlayer.cpp and softsurface.cpp of NBlood (af094bfa):
// video modes, the 8-bit frame, keys, mouse and gamepad.
//
// The classic renderer draws 8-bit pixels into one frame. videoShowFrame()
// turns it into an RGB565 picture through the palette and offers that to
// tpk_display, whose task scales and rotates it onto the panel (PPA).

#include <atomic>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "a.h"
#include "build.h"
#include "compat.h"
#include "baselayer.h"
#include "control.h"
#include "keyboard.h"
#include "osd.h"
#include "palette.h"
#include "renderlayer.h"
#include "softsurface.h"
#include "engine_priv.h"

#include "bl_tanmatsu.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"

static char const TAG[] = "layer";

// What baselayer.h, build.h and sdlayer.h declare

int32_t inputchecked = 0;
char    quitevent = 0, appactive = 1, novideo = 0;
int32_t maxrefreshfreq = 0;
int32_t xres = -1, yres = -1, bpp = 0, fullscreen = 0, bytesperline;
double  refreshfreq = 60.0;
intptr_t frameplace = 0;
int32_t lockcount = 0;
char    modechange = 1;
char    offscreenrendering = 0;
char    videomodereset = 0;
int32_t nofog = 0;

bool    g_ImGuiCaptureInput = false;
bool    g_ImGuiFrameActive  = false;
uint8_t g_ImGuiCapturedDevices = 0;

void engineBeginImGuiFrame(void) {}
void engineEndImGuiInput(void) {}
void engineBeginImGuiInput(void) {}

int32_t startwin_open(void) { return 0; }
int32_t startwin_close(void) { return 0; }
int32_t startwin_puts(const char*) { return 0; }
int32_t startwin_idle(void*) { return 0; }
int32_t startwin_settitle(const char*) { return 0; }
int32_t startwin_run(void) { return 1; }
bool    startwin_isopen(void) { return false; }

int32_t wm_msgbox(const char* name, const char* fmt, ...)
{
    char    text[512];
    va_list va;
    va_start(va, fmt);
    vsnprintf(text, sizeof(text), fmt, va);
    va_end(va);
    ESP_LOGE(TAG, "%s: %s", name, text);
    bl_tanmatsu_fatal(text);
    return 0;
}

int32_t wm_ynbox(const char* name, const char* fmt, ...)
{
    char    text[512];
    va_list va;
    va_start(va, fmt);
    vsnprintf(text, sizeof(text), fmt, va);
    va_end(va);
    ESP_LOGW(TAG, "%s: %s (answered yes)", name, text);
    return 1;
}

void wm_setapptitle(const char*) {}

int32_t initsystem(void)
{
    timerInit(CLOCKTICKSPERSECOND);
    frameplace    = 0;
    lockcount     = 0;
    g_numdisplays = 1;
    return 0;
}

void uninitsystem(void) { uninitinput(); }

void system_getcvars(void) { vsync = videoSetVsync(vsync); }

int debugprintf(const char*, ...) { return 0; }

// Video modes. The panel is 800x480 with square pixels. The first is the
// default: exactly twice as large on the panel.

static vec2_t const modes[] = {{400, 240}, {320, 200}, {640, 384}, {800, 480}};

void videoGetModes(int)
{
    static bool done;
    if (done)
        return;
    done         = true;
    validmodecnt = 0;
    // Largest first, as the menu expects.
    static uint8_t const order[] = {3, 2, 0, 1};
    for (int fs = 1; fs >= 0; fs--)
        for (auto i : order)
        {
            auto& m = validmode[validmodecnt++];
            m.xdim  = modes[i].x;
            m.ydim  = modes[i].y;
            m.bpp   = 8;
            m.fs    = fs;
        }
}

int32_t videoCheckMode(int32_t* x, int32_t* y, int32_t c, int32_t fs, int32_t)
{
    videoGetModes(-1);
    if (c > 8)
        return -1;
    int nearest = -1, best = INT32_MAX;
    for (int i = 0; i < validmodecnt; i++)
    {
        if (validmode[i].fs != !!fs)
            continue;
        int const d = klabs(validmode[i].xdim - *x) + klabs(validmode[i].ydim - *y);
        if (d < best)
            best = d, nearest = i;
    }
    if (nearest >= 0)
    {
        *x = validmode[nearest].xdim;
        *y = validmode[nearest].ydim;
    }
    return nearest;
}

char const* videoGetDisplayName(int) { return "Tanmatsu"; }

int32_t videoSetVsync(int32_t) { return 0; }

// The frame that the engine draws into, 8 bits a pixel. Up to 400x240 it is
// in internal RAM: the renderer writes its pixels in columns, and reads back
// what it wrote (translucency). That one is taken before the game starts,
// while there is a block of its size, and stays.

#define SMALL_FRAME_BYTES (400 * 240)

static uint8_t* small_frame;
static uint8_t* large_frame;
static uint8_t* frame;  // one of the two
static vec2_t   frame_size;

extern "C" void bl_video_reserve(void)
{
    if (small_frame != nullptr)
        return;
    small_frame = (uint8_t*)heap_caps_aligned_calloc(128, 1, SMALL_FRAME_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (small_frame == nullptr)
    {
        ESP_LOGW(TAG, "The frame goes to PSRAM");
        small_frame = (uint8_t*)heap_caps_aligned_calloc(128, 1, SMALL_FRAME_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
}

bool softsurface_initialize(vec2_t size, vec2_t)
{
    softsurface_destroy();
    int const bytes = size.x * size.y;
    frame_size      = size;
    if (bytes > SMALL_FRAME_BYTES)
        frame = large_frame = (uint8_t*)heap_caps_aligned_calloc(128, 1, (bytes + 127) & ~127, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    else
        frame = small_frame;
    if (frame == nullptr)
        bl_tanmatsu_fatal("The game ran out of memory for the picture.");
    memset(frame, 0, bytes);
    return true;
}

void softsurface_destroy()
{
    heap_caps_free(large_frame);
    large_frame = nullptr;
    frame       = nullptr;
}

void     softsurface_setPalette(void*, uint32_t, uint32_t, uint32_t) {}
uint8_t* softsurface_getBuffer() { return frame; }
vec2_t   softsurface_getBufferResolution() { return frame_size; }
vec2_t   softsurface_getDestinationBufferResolution() { return frame_size; }
void     softsurface_blitBuffer(uint32_t*, uint32_t) {}

// The pictures that the panel shows

#define PICTURES 3
static uint16_t* pictures[PICTURES];  // RGB565
static bool      display_ready;
static uint16_t  lut[256];            // palette index to RGB565
static bool      palette_changed;     // since the last picture
static int64_t   last_present;

static bool    show_fps;
static int     fps_now, fps_count;
static int64_t fps_since;

#ifndef BLOOD_RELEASE
// The frame split: how the time between two pictures was spent.
static int64_t  stat_start, stat_convert, stat_wait;
static uint32_t stat_frames, stat_worst;
#endif

static void free_pictures(void)
{
    for (auto& p : pictures)
    {
        heap_caps_free(p);
        p = nullptr;
    }
}

int32_t videoSetMode(int32_t x, int32_t y, int32_t c, int32_t fs)
{
    if (videoCheckMode(&x, &y, c, fs, 0) < 0)
        return -1;

    if (x != xres || y != yres || !display_ready || pictures[0] == nullptr)
    {
        // Three pictures and the frame, or a "no" while the old ones are
        // still there. The old mode is then set again, so it must not look
        // as if it were set.
        size_t const old    = pictures[0] != nullptr ? (size_t)xres * yres * 2 * PICTURES : 0;
        size_t const wanted = (size_t)x * y * (2 * PICTURES + 1) + 256 * 1024;
        if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM) + old < wanted)
        {
            ESP_LOGE(TAG, "No memory for %dx%d", x, y);
            videomodereset = 1;
            return -1;
        }
        if (display_ready)
            tpk_display_present_wait();
        free_pictures();
        for (auto& p : pictures)
        {
            p = tpk_display_alloc_buffer(x, y);
            if (p == nullptr)
            {
                ESP_LOGE(TAG, "No memory for the pictures of %dx%d", x, y);
                free_pictures();
                videomodereset = 1;
                return -1;
            }
        }
        esp_err_t const res = display_ready ? tpk_display_set_picture_size(x, y) : tpk_display_init(x, y);
        if (res != ESP_OK)
        {
            ESP_LOGE(TAG, "Display set-up failed: %s", esp_err_to_name(res));
            free_pictures();
            videomodereset = 1;
            return -1;
        }
        display_ready = true;
        ESP_LOGI(TAG, "Video mode %dx%d", x, y);
    }

    xres           = x;
    yres           = y;
    bpp            = c;
    fullscreen     = fs;
    numpages       = 1;
    frameplace     = 0;
    lockcount      = 0;
    modechange     = 1;
    videomodereset = 0;
    gammabrightness = 0;  // the engine puts brightness and gamma in the palette
    g_displayindex  = 0;
    videoFadePalette(palfadergb.r, palfadergb.g, palfadergb.b, palfadedelta);
    return 0;
}

void videoResetMode(void) { videomodereset = 1; }

// As in sdlayer.cpp: mirrors draw into a buffer of their own.
void videoBeginDrawing(void)
{
    if (lockcount++ > 0)
        return;

    static intptr_t backupFrameplace = 0;

    if (inpreparemirror)
    {
        if (offscreenrendering)
        {
            if (!backupFrameplace)
                backupFrameplace = frameplace;
            else if (frameplace != (intptr_t)mirrorBuffer && frameplace != backupFrameplace)
                return;
        }

        frameplace = (intptr_t)mirrorBuffer;

        if (offscreenrendering)
            return;
    }
    else if (offscreenrendering)
    {
        if (backupFrameplace)
        {
            frameplace       = backupFrameplace;
            backupFrameplace = 0;
        }
        return;
    }
    else
        frameplace = (intptr_t)frame;

    if (modechange)
    {
        bytesperline = xdim;
        calc_ylookup(bytesperline, ydim);
        modechange = 0;
    }
}

void videoEndDrawing(void)
{
    if (!frameplace)
        return;
    if (lockcount > 1)
    {
        lockcount--;
        return;
    }
    if (!offscreenrendering)
        frameplace = 0;
    lockcount = 0;
}

static IRAM_ATTR __attribute__((noinline, optimize("O3"))) void convert(uint16_t* __restrict out, uint8_t const* __restrict in, int n)
{
    uint16_t const* const table = lut;
    // Both buffers start on a cache line and every mode is a multiple of 4.
    uint32_t*       q = (uint32_t*)out;
    uint32_t const* p = (uint32_t const*)in;
    for (int i = 0; i < n; i += 4)
    {
        uint32_t const v = *p++;
        q[0] = table[v & 0xFF] | ((uint32_t)table[(v >> 8) & 0xFF] << 16);
        q[1] = table[(v >> 16) & 0xFF] | ((uint32_t)table[v >> 24] << 16);
        q += 2;
    }
}

// Both cores make the picture, a few rows at a time: each takes the next
// strip that is left. A core that is busy with the sound does fewer.
#define STRIP_ROWS 8

static struct
{
    uint16_t*         out;
    uint8_t const*    in;
    int               width, rows;
    std::atomic<int>  left{0};  // strips to take; 0 and below: none
    std::atomic<int>  done{0};
} job;
static TaskHandle_t convert_helper;

static IRAM_ATTR void convert_strips(void)
{
    for (;;)
    {
        // Read the job only with a strip in hand: while one is out, the job
        // cannot change. A helper that comes late finds none.
        int const i = job.left.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (i < 0)
            return;
        int const from = i * STRIP_ROWS;
        int const rows = job.rows - from < STRIP_ROWS ? job.rows - from : STRIP_ROWS;
        convert(job.out + from * job.width, job.in + from * job.width, rows * job.width);
        job.done.fetch_add(1, std::memory_order_release);
    }
}

static void convert_task(void*)
{
    for (;;)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        convert_strips();
    }
}

static void convert_picture(uint16_t* out, uint8_t const* in, int width, int rows)
{
    // Above the sound's task (10): else the game would wait for a strip that
    // the mixer interrupted. This one takes at most 1.5 ms.
    static bool tried;
    if (!tried)
    {
        tried = true;
        if (xTaskCreatePinnedToCore(convert_task, "bl-convert", 2048, nullptr, 11, &convert_helper, 1) != pdPASS)
            convert_helper = nullptr;
    }
    job.out   = out;
    job.in    = in;
    job.width = width;
    job.rows  = rows;
    int const strips = (rows + STRIP_ROWS - 1) / STRIP_ROWS;
    job.done.store(0, std::memory_order_relaxed);
    job.left.store(strips, std::memory_order_release);
    if (convert_helper != nullptr)
        xTaskNotifyGive(convert_helper);
    convert_strips();
    while (job.done.load(std::memory_order_acquire) < strips)
        ;
}

// A 3x5 digit font for the frame rate, one bit for each pixel, top row first.
static uint16_t const digit_font[10] = {
    075557, 022222, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717,
};

static void draw_fps(uint16_t* picture, int w)
{
    char      text[8];
    int const len = snprintf(text, sizeof(text), "%d", fps_now);
    for (int c = 0; c < len && c < 3; c++)
    {
        uint16_t const glyph = digit_font[text[c] - '0'];
        for (int y = 0; y < 10; y++)
            for (int x = 0; x < 6; x++)
                picture[(2 + y) * w + 2 + c * 8 + x] = (glyph >> (14 - ((y / 2) * 3 + x / 2))) & 1 ? 0xFFFF : 0;
    }
}

static void present(void)
{
    if (!display_ready || pictures[0] == nullptr || frame == nullptr || frame_size.x != xres || frame_size.y != yres)
        return;

#ifndef BLOOD_RELEASE
    bl_autorun_picture(frame, xres, yres, lut);
#endif
    int64_t const t0 = esp_timer_get_time();
    // Three pictures: one on its way to the panel, one waiting, one free.
    uint16_t* picture = nullptr;
    while (picture == nullptr)
    {
        for (auto p : pictures)
            if (!tpk_display_picture_busy(p))
            {
                picture = p;
                break;
            }
        if (picture == nullptr)
            tpk_display_present_wait_ms(100);
    }
    int64_t const t1 = esp_timer_get_time();
    convert_picture(picture, frame, xres, yres);
    if (show_fps)
        draw_fps(picture, xres);
    int64_t const t2 = esp_timer_get_time();
    tpk_display_present_async(picture);
    palette_changed = false;

    fps_count++;
    if (t2 - fps_since >= 1000000)
    {
        fps_now   = (int)((fps_count * 1000000LL + 500000) / (t2 - fps_since));
        fps_count = 0;
        fps_since = t2;
    }
#ifndef BLOOD_RELEASE
    if (last_present != 0 && t2 - last_present > stat_worst)
        stat_worst = (uint32_t)(t2 - last_present);
    stat_wait += t1 - t0;
    stat_convert += t2 - t1;
    stat_frames++;
    if (t2 - stat_start >= 4000000)
    {
        if (stat_start != 0 && stat_frames > 0)
        {
            int64_t const span = t2 - stat_start;
            ESP_LOGI(TAG, "%dx%d: %u.%u fps, %u us a frame: %u convert, %u wait; worst %u us", xres, yres,
                     (unsigned)(stat_frames * 1000000LL / span), (unsigned)(stat_frames * 10000000LL / span % 10),
                     (unsigned)(span / stat_frames), (unsigned)(stat_convert / stat_frames),
                     (unsigned)(stat_wait / stat_frames), (unsigned)stat_worst);
        }
        stat_start   = t2;
        stat_convert = stat_wait = 0;
        stat_frames = stat_worst = 0;
    }
#endif
    last_present = t2;
    tpk_crashlog_progress();
}

void videoShowFrame(int32_t)
{
    if (offscreenrendering)
        return;
    if (lockcount)
    {
        ESP_LOGW(TAG, "The frame was still locked %d deep", lockcount);
        while (lockcount)
            videoEndDrawing();
    }
    present();
}

int32_t videoUpdatePalette(int32_t, int32_t)
{
    for (int i = 0; i < 256; i++)
    {
        auto const&    p = curpalettefaded[i];
        uint16_t const v = ((p.r >> 3) << 11) | ((p.g >> 2) << 5) | (p.b >> 3);
        if (lut[i] != v)
        {
            lut[i]          = v;
            palette_changed = true;
        }
    }
    return 0;
}

int32_t videoSetGamma(void) { return 0; }

extern "C" void bl_video_toggle_fps(void) { show_fps = !show_fps; }

extern "C" void bl_video_stop(void)
{
    if (display_ready)
        tpk_display_present_wait_ms(500);
}

// Input

static bool pad_present;

extern "C" void bl_layer_gamepad(void)
{
    if (pad_present)
        return;
    pad_present = true;
    ESP_LOGI(TAG, "A gamepad");
    if (g_controllerHotplugCallback)
        g_controllerHotplugCallback();
}

// Called at the start, and again when the first gamepad shows up.
void joyScanDevices()
{
    if (!pad_present)
    {
        inputdevices &= ~DEV_JOYSTICK;
        return;
    }
    static int32_t axes[6];
    joystick.flags            = 0;
    joystick.numBalls         = 0;
    joystick.numHats          = 0;
    joystick.numAxes          = 6;
    joystick.numButtons       = 15;
    joystick.validButtons     = (1u << 15) - 1;
    joystick.isGameController = 1;
    joystick.hasRumble        = 0;
    joystick.pAxis            = axes;
    joystick.pHat             = nullptr;
    inputdevices |= DEV_JOYSTICK;
}

const char* joyGetName(int32_t what, int32_t num)
{
    static char const* const axes[]    = {"Left Stick X-Axis",  "Left Stick Y-Axis", "Right Stick X-Axis",
                                          "Right Stick Y-Axis", "Left Trigger",      "Right Trigger"};
    static char const* const buttons[] = {"A",          "B",           "X",             "Y",              "Back",
                                          "Guide",      "Start",       "Left Stick",    "Right Stick",    "Left Shoulder",
                                          "Right Shoulder", "D-Pad Up", "D-Pad Down",   "D-Pad Left",     "D-Pad Right"};
    if (what == 0)
        return (unsigned)num < ARRAY_SIZE(axes) ? axes[num] : NULL;
    if (what == 1)
        return (unsigned)num < ARRAY_SIZE(buttons) ? buttons[num] : NULL;
    return NULL;
}

// Key names for the engine's console and menus, by scan code.
static struct { uint8_t code; char const* name; } const key_names[] = {
    {0x01, "Escape"}, {0x0e, "Backspace"}, {0x0f, "Tab"}, {0x1c, "Return"}, {0x1d, "Left Ctrl"}, {0x2a, "Left Shift"},
    {0x36, "Right Shift"}, {0x37, "Keypad *"}, {0x38, "Left Alt"}, {0x39, "Space"}, {0x3a, "CapsLock"},
    {0x45, "Numlock"}, {0x46, "ScrollLock"}, {0x47, "Keypad 7"}, {0x48, "Keypad 8"}, {0x49, "Keypad 9"},
    {0x4a, "Keypad -"}, {0x4b, "Keypad 4"}, {0x4c, "Keypad 5"}, {0x4d, "Keypad 6"}, {0x4e, "Keypad +"},
    {0x4f, "Keypad 1"}, {0x50, "Keypad 2"}, {0x51, "Keypad 3"}, {0x52, "Keypad 0"}, {0x53, "Keypad ."},
    {0x57, "F11"}, {0x58, "F12"}, {0x59, "Pause"}, {0x9c, "Keypad Enter"}, {0x9d, "Right Ctrl"}, {0xb5, "Keypad /"},
    {0xb8, "Right Alt"}, {0xc7, "Home"}, {0xc8, "Up"}, {0xc9, "PageUp"}, {0xcb, "Left"}, {0xcd, "Right"},
    {0xcf, "End"}, {0xd0, "Down"}, {0xd1, "PageDown"}, {0xd2, "Insert"}, {0xd3, "Delete"},
};

int32_t initinput(void (*hotplugCallback)(void) /*= nullptr*/)
{
    if (hotplugCallback)
        g_controllerHotplugCallback = hotplugCallback;

    inputdevices   = DEV_KEYBOARD | DEV_MOUSE;
    g_mouseGrabbed = false;

    memset(g_keyNameTable, 0, sizeof(g_keyNameTable));
    for (int i = 2; i < 0x36; i++)  // the characters
        if (g_keyAsciiTable[i] > ' ')
        {
            g_keyNameTable[i][0] = Btoupper(g_keyAsciiTable[i]);
            g_keyNameTable[i][1] = 0;
        }
    for (int i = 0; i < 10; i++)
        Bsnprintf(g_keyNameTable[0x3b + i], sizeof(g_keyNameTable[0]), "F%d", i + 1);
    for (auto const& k : key_names)
        Bstrncpyz(g_keyNameTable[k.code], k.name, sizeof(g_keyNameTable[0]));

    if ((g_controllerSupportFlags & CONTROLLER_DISABLED) == 0)
        joyScanDevices();

    bl_input_start();
#ifndef BLOOD_RELEASE
    // The USB host takes the USB console away: a test run reads it.
    if (!bl_autorun_active() || bl_autorun_usb())
#endif
        bl_input_start_usb();
    return 0;
}

void uninitinput(void) { mouseUninit(); }

void mouseInit(void) { mouseGrabInput(g_mouseEnabled = g_mouseLockedToWindow); }

void mouseUninit(void)
{
    mouseGrabInput(0);
    g_mouseEnabled = 0;
}

void mouseGrabInput(bool grab)
{
    if (grab != g_mouseGrabbed)
        g_mousePos.x = g_mousePos.y = 0;
    g_mouseGrabbed = grab;
}

void mouseLockToWindow(char a)
{
    if (!(a & 2))
    {
        mouseGrabInput(a);
        g_mouseLockedToWindow = g_mouseGrabbed;
    }
}

void mouseMoveToCenter(void) { g_mouseAbs = {xres >> 1, yres >> 1}; }

int32_t handleevents_peekkeys(void) { return 0; }

void handleevents_updatemousestate(uint8_t state)
{
    g_mouseClickState = state ? MOUSE_PRESSED : MOUSE_RELEASED;
}

// Keys

#define KEY_SPACE 0x39
#define KEY_PAUSE 0x59

static uint8_t held[NUMKEYS];  // how many of the badge's keys hold a code (X and the right space bar)

static void set_key(uint8_t code, bool down)
{
    if (down)
    {
        if (!keyGetState(code) && keypresscallback)
            keypresscallback(code, 1);
        keySetState(code, 1);
        return;
    }
    keySetState(code, 0);
    if (keypresscallback)
        keypresscallback(code, 0);
}

static void release_all(void)
{
    memset(held, 0, sizeof(held));
    for (int j = 0; j < NUMKEYS; ++j)
        if (keyGetState(j))
            set_key(j, false);
}

// The character that a key types, on a US keyboard.
static char character(uint8_t code)
{
    // The open console keeps Shift and Ctrl to itself.
    int const  flags = osd != nullptr ? osd->flags : 0;
    bool const ctrl  = keyGetState(sc_LeftControl) || keyGetState(sc_RightControl) || (flags & OSD_CTRL);
    bool const shift = keyGetState(sc_LeftShift) || keyGetState(sc_RightShift) || (flags & OSD_SHIFT);
    if (ctrl)
    {
        char const c = code < 128 ? g_keyAsciiTable[code] : 0;
        if (c >= 'a' && c <= 'z')
            return c - 'a' + 1;
    }
    switch (code)
    {
        case 0x1c:
        case 0x9c: return 13;
        case 0x01: return 27;
        case 0x0e: return 8;
        case 0x0f: return 9;
    }
    if (code >= 128)
        return 0;
    return shift ? g_keyAsciiTableShift[code] : g_keyAsciiTable[code];
}

static void key(uint8_t code, bool down, bool repeat)
{
    if (down)
    {
        char const ch = character(code);
        if (ch && !keyBufferFull() && ch != g_keyAsciiTable[OSD_OSDKey() & 127])
            if (OSD_HandleChar(ch))
                keyBufferInsert(ch);
    }
    int const j = OSD_HandleScanCode(code, down);
    if (j <= 0)
    {
        if (j == -1)  // the console opened or closed
            release_all();
        return;
    }
    if (!down)
    {
        if (held[code] > 0 && --held[code] > 0)
            return;
        if (code == KEY_PAUSE)  // the game clears it when it has seen it
            return;
    }
    else if (repeat)
    {
        keySetState(code, 1);
        return;
    }
    else
        held[code]++;
    set_key(code, down);
}

// The badge sends no repeats. In menus and in the console these keys do.
static uint8_t repeat_code;
static int64_t repeat_at;

static bool repeats(uint8_t code)
{
    switch (code)
    {
        case 0xc8: case 0xd0: case 0xcb: case 0xcd: case 0xc9: case 0xd1: case 0x0e: return true;
    }
    return false;
}

// What the left and right space bars sent when they went down: in play a key
// of their own, in menus and text a space.
static uint8_t bar_sent[3];

static void handle_event(bl_event_t const& ev)
{
    uint8_t code = ev.code;
    if (ev.bar != BL_BAR_NONE)
    {
        if (ev.down)
        {
            if (!bl_game_in_play())
            {
                // The key set-up menu takes the last key from here.
                if (keypresscallback)
                    keypresscallback(code, 1);
                code = KEY_SPACE;
            }
            bar_sent[ev.bar] = code;
        }
        else
            code = bar_sent[ev.bar];
    }
    if (ev.down && repeats(code))
    {
        repeat_code = code;
        repeat_at   = esp_timer_get_time() + 400000;
    }
    else if (!ev.down && code == repeat_code)
        repeat_code = 0;
    key(code, ev.down, false);
}

// The game pumps events twice in a frame, and reads the keys before the
// first of them (CONTROL_GetInput() in mact/src/control.cpp sets
// inputchecked). A key that went down in one and up in the other would never
// be seen, so presses and releases are handed out only after a read, and one
// change for each key at a time. Loops that never read (films, credits,
// loading) get them too, with 60 ms between two changes of one key.
//
// A menu takes one key when it looks and forgets the others: there the next
// press waits until the menu has looked again.
static bl_event_t waiting;
static bool       has_waiting;

// The play begins, after a menu or a level load: a key that was tapped before
// is not for it. One that is still down is, such as a step forward.
static void forget_taps(void)
{
    bl_event_t held_down[16], ev;
    int        count = 0;
    bool       more  = has_waiting;
    has_waiting      = false;
    for (ev = waiting; more || bl_input_poll(&ev); more = false)
    {
        if (ev.down)
        {
            if (count < 16)
                held_down[count++] = ev;
            continue;
        }
        int i = 0;
        while (i < count && (held_down[i].code != ev.code || held_down[i].bar != ev.bar))
            i++;
        if (i == count)
        {
            handle_event(ev);  // it went down before all these
            continue;
        }
        for (count--; i < count; i++)
            held_down[i] = held_down[i + 1];
    }
    for (int i = 0; i < count; i++)
        handle_event(held_down[i]);
}

static void hand_out_events(bool after_read)
{
    static bool       left_play;
    static uint32_t   key_look;
    static int64_t    key_at;
    static int64_t    changed_at[NUMKEYS];
    static uint32_t   changed_in[NUMKEYS], pump;
    int64_t const     now = esp_timer_get_time();

    pump++;
    if (bl_input_overflowed())
    {
        ESP_LOGW(TAG, "Key events were lost");
        release_all();
    }
    bool const begins = left_play && after_read && bl_game_in_play();
    left_play         = !bl_game_in_play() || (left_play && !begins);
    if (begins)
        forget_taps();
    // The engine's key buffer has room for 32. A key that forget_taps() put
    // down must be seen before its release.
    for (int n = 0; n < 16 && !begins; n++)
    {
        if (!has_waiting && !bl_input_poll(&waiting))
            break;
        has_waiting        = true;
        uint8_t const code = waiting.code;
        if (changed_in[code] == pump || (!after_read && now - changed_at[code] < 60000))
            break;
        if (waiting.down && bl_game_in_menu())
        {
            if (key_look == bl_menu_looks && now - key_at < BL_UNSEEN_MENU_US)
                break;
            key_look = bl_menu_looks;
            key_at   = now;
        }
        changed_in[code] = pump;
        changed_at[code] = now;
        has_waiting      = false;
        handle_event(waiting);
    }
    if (repeat_code != 0 && now >= repeat_at && !bl_game_in_play())
    {
        repeat_at = now + 100000;
        key(repeat_code, true, true);
    }
    bl_presses_pump(after_read, last_present);
}

// A film or a page that waits for a press begins: what was pressed before it
// is not for it. (../patches.cmake: credits.cpp)
extern "C" void bl_forget_presses(void)
{
    if (has_waiting && waiting.down)
        has_waiting = false;
    // A release still counts, or the key would stay down.
    bl_event_t ev;
    while (bl_input_poll(&ev))
        if (!ev.down)
            handle_event(ev);
    bl_presses_forget();
}

int32_t handleevents(void)
{
    static bool    unread;  // the last call came without a read before it
    static int64_t last_nap, seen_picture;
    bool const     after_read = inputchecked != 0;
    bool const     waiting    = !after_read && unread;
    int32_t        rv         = 0;

    if (inputchecked && g_mouseEnabled)
    {
        if (g_mouseCallback)
        {
            if (g_mouseBits & 16)
                g_mouseCallback(5, 0);
            if (g_mouseBits & 32)
                g_mouseCallback(6, 0);
        }
        OSD_HandleWheel();
        g_mouseBits &= ~(16 | 32);
    }

    int dx, dy;
    if (bl_mouse_move(&dx, &dy))
    {
        g_mouseAbs.x = clamp(g_mouseAbs.x + dx, 0, xres - 1);
        g_mouseAbs.y = clamp(g_mouseAbs.y + dy, 0, yres - 1);
        if (g_mouseGrabbed)
        {
            g_mousePos.x += dx;
            g_mousePos.y += dy;
        }
    }
    if (after_read || waiting)
        hand_out_events(after_read);
    unread = !after_read;

    if (bl_tanmatsu_leaving())
    {
        // Every time: the start of the main loop clears it. A film or the
        // credits end with a key.
        static int64_t last_key;
        int64_t const  now = esp_timer_get_time();
        bl_game_quit();
        if (now - last_key > 300000)
        {
            last_key = now;
            keyBufferInsert(27);
            set_key(sc_Escape, true);
            set_key(sc_Escape, false);
        }
        rv = -1;
    }

    inputchecked = 0;
    timerUpdateClock();
    tpk_crashlog_progress();

    // A fade changes the palette and draws nothing: show the last frame
    // through the new palette.
    int64_t const now = esp_timer_get_time();
    if (palette_changed && lockcount == 0 && now - last_present > 30000)
        present();

    // A loop that only waits for the clock: let the other tasks of this core
    // run. Also ten times a second in play, for the idle task.
    // A demo draws without a read: that is no waiting.
    bool const drawn = last_present != seen_picture;
    seen_picture     = last_present;
    if ((waiting && !drawn) || now - last_nap > 100000)
    {
        last_nap = now;
        vTaskDelay(1);
    }
    return rv;
}

// The SDL calls of shim/SDL.h

extern "C" {

void SDL_AtomicLock(SDL_SpinLock* lock)
{
    while (__atomic_exchange_n(lock, 1, __ATOMIC_ACQUIRE) != 0)
        vTaskDelay(1);
}
void SDL_AtomicUnlock(SDL_SpinLock* lock) { __atomic_store_n(lock, 0, __ATOMIC_RELEASE); }
bool SDL_AtomicTryLock(SDL_SpinLock* lock) { return __atomic_exchange_n(lock, 1, __ATOMIC_ACQUIRE) == 0; }

uint64_t SDL_GetPerformanceCounter(void) { return (uint64_t)esp_timer_get_time(); }
uint64_t SDL_GetPerformanceFrequency(void) { return 1000000; }

int         SDL_Init(uint32_t) { return 0; }
int         SDL_InitSubSystem(uint32_t) { return 0; }
uint32_t    SDL_WasInit(uint32_t flags) { return flags; }
const char* SDL_GetError(void) { return ""; }

// The settings of a first start take this as the game's resolution.
int SDL_GetDesktopDisplayMode(int, SDL_DisplayMode* mode)
{
    *mode              = {};
    mode->w            = modes[0].x;
    mode->h            = modes[0].y;
    mode->refresh_rate = 60;
    return 0;
}

void SDL_WarpMouseInWindow(SDL_Window*, int, int) {}

int SDL_WaitEvent(SDL_Event*)
{
    vTaskDelay(pdMS_TO_TICKS(10));
    return 0;
}

int SDL_WaitEventTimeout(SDL_Event*, int timeout)
{
    vTaskDelay(pdMS_TO_TICKS(timeout > 0 && timeout < 10 ? timeout : 10));
    return 0;
}

}  // extern "C"
