/*
 * core.display (DT501 / ew_wayland) — zero-offset PLT hooks inside dt501_rx_gui.
 *
 *  - EwBspDisplayCommitBuffer: counts frames for tgd's health check and caches
 *    the last committed 240x240 ARGB8888 buffer for `tg dev snap`.
 *  - EwProcessSignals: drains the ui_post queue on the UI thread.
 *  - EwBspGetTouchEvent / EwBspGetKeyCommand: swallows stock UI input while an
 *    app holds run/display/gui_hide, and watches a right-to-left swipe gesture
 *    to open the console (core.settings) via a launch request.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>

#include "tg.h"
#include "tg_request.h"
#include "tg_status.h"
#include "tg_sym.h"
#include "tgc.h"

TG_MOD("core.display");

#define SWIPE_START_MIN_X 150
#define SWIPE_MIN_DX 80
#define SWIPE_MAX_DY 60
#define SWIPE_MAX_MS 700

static const tg_host *H;
static char g_hide[256], g_hidden[256], g_req[256], g_cap[256];

static volatile int g_active;
static volatile unsigned long g_frames;
static void *volatile g_last_fb;
static volatile int g_hidden_now;
static volatile int g_console_key = 1;
static volatile int g_console_want;
static volatile unsigned long g_kf_dropped;

/* ---- stock main screen status pill (generic tg_status reader) ------------- */

#define PILL_MAX_TXT 24
#define PILL_H       24
#define PILL_Y       162

static struct {
    int active, tone;
    int x, y, w, h;
    char mod[40];
    char text[PILL_MAX_TXT + 1];
} g_badge;
static pthread_mutex_t g_badge_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_badge_active;
static int g_badge_tap_in;
static uint32_t g_strip_save[TG_SCREEN_W * PILL_H];
static void *g_strip_addr;
static int g_strip_valid;
static int g_badge_painted;

typedef void (*commit_buf_fn)(void *addr);
static commit_buf_fn g_real_commit;
static int api_ui_post(void (*fn)(void *), void *arg);

static uint32_t badge_dot_color(int tone) {
    switch (tone) {
    case TG_TONE_GREEN: return 0xff3ec46du;
    case TG_TONE_AMBER: return 0xffffb020u;
    case TG_TONE_RED:   return 0xffe5484du;
    case TG_TONE_BLUE:  return 0xff3b8cf6u;
    default:            return 0xff8b949eu;
    }
}

/* Compact 5x7 uppercase bitmap font (ASCII 32..95, 5 bytes/glyph, bit 0 = top row). */
static void glyph5x7(char c, uint8_t out[5]) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    memset(out, 0, 5);
    static const uint8_t F[][5] = {
        [' '-32]={0x00,0x00,0x00,0x00,0x00}, ['-'-32]={0x08,0x08,0x08,0x08,0x08},
        ['.'-32]={0x00,0x60,0x60,0x00,0x00}, ['/'-32]={0x20,0x10,0x08,0x04,0x02},
        [':'-32]={0x00,0x36,0x36,0x00,0x00},
        ['0'-32]={0x3e,0x51,0x49,0x45,0x3e}, ['1'-32]={0x00,0x42,0x7f,0x40,0x00},
        ['2'-32]={0x42,0x61,0x51,0x49,0x46}, ['3'-32]={0x21,0x41,0x45,0x4b,0x31},
        ['4'-32]={0x18,0x14,0x12,0x7f,0x10}, ['5'-32]={0x27,0x45,0x45,0x45,0x39},
        ['6'-32]={0x3c,0x4a,0x49,0x49,0x30}, ['7'-32]={0x01,0x71,0x09,0x05,0x03},
        ['8'-32]={0x36,0x49,0x49,0x49,0x36}, ['9'-32]={0x06,0x49,0x49,0x29,0x1e},
        ['A'-32]={0x7e,0x11,0x11,0x11,0x7e}, ['B'-32]={0x7f,0x49,0x49,0x49,0x36},
        ['C'-32]={0x3e,0x41,0x41,0x41,0x22}, ['D'-32]={0x7f,0x41,0x41,0x22,0x1c},
        ['E'-32]={0x7f,0x49,0x49,0x49,0x41}, ['F'-32]={0x7f,0x09,0x09,0x09,0x01},
        ['G'-32]={0x3e,0x41,0x49,0x49,0x7a}, ['H'-32]={0x7f,0x08,0x08,0x08,0x7f},
        ['I'-32]={0x00,0x41,0x7f,0x41,0x00}, ['J'-32]={0x20,0x40,0x41,0x3f,0x01},
        ['K'-32]={0x7f,0x08,0x14,0x22,0x41}, ['L'-32]={0x7f,0x40,0x40,0x40,0x40},
        ['M'-32]={0x7f,0x02,0x0c,0x02,0x7f}, ['N'-32]={0x7f,0x04,0x08,0x10,0x7f},
        ['O'-32]={0x3e,0x41,0x41,0x41,0x3e}, ['P'-32]={0x7f,0x09,0x09,0x09,0x06},
        ['Q'-32]={0x3e,0x41,0x51,0x21,0x5e}, ['R'-32]={0x7f,0x09,0x19,0x29,0x46},
        ['S'-32]={0x46,0x49,0x49,0x49,0x31}, ['T'-32]={0x01,0x01,0x7f,0x01,0x01},
        ['U'-32]={0x3f,0x40,0x40,0x40,0x3f}, ['V'-32]={0x1f,0x20,0x40,0x20,0x1f},
        ['W'-32]={0x3f,0x40,0x38,0x40,0x3f}, ['X'-32]={0x63,0x14,0x08,0x14,0x63},
        ['Y'-32]={0x07,0x08,0x70,0x08,0x07}, ['Z'-32]={0x61,0x51,0x49,0x45,0x43},
    };
    if (c >= 32 && c <= 90) memcpy(out, F[c - 32], 5);
}

typedef void (*get_pitches_fn)(int *pitch_x, int *pitch_y);
static int fb_stride_px(void) {
    static get_pitches_fn get_pitches;
    static int stride_px, logged_pitch;
    if (!stride_px) {
        if (!get_pitches) get_pitches = (get_pitches_fn)tg_sym("EwBspGetPitches");
        int px = 0, py = 0;
        if (get_pitches) get_pitches(&px, &py);
        if (py >= TG_SCREEN_W * 4 && px > 0 && (py % px) == 0) stride_px = py / px;
        else if (py >= TG_SCREEN_W && (py % 4) == 0) stride_px = py / 4;
        else stride_px = TG_SCREEN_W;
        if (!logged_pitch++) TG_LOG(H, TG_INFO, "screencap: pitches x=%d y=%d -> stride_px=%d", px, py, stride_px);
    }
    return stride_px;
}

static inline void put_px_r180(uint32_t *fb, int stride_px, int x, int y, uint32_t argb) {
    if (x < 0 || x >= TG_SCREEN_W || y < 0 || y >= TG_SCREEN_H) return;
    fb[(size_t)(TG_SCREEN_H - 1 - y) * (size_t)stride_px + (size_t)(TG_SCREEN_W - 1 - x)] = argb;
}

static inline uint32_t get_px_r180(const uint32_t *fb, int stride_px, int x, int y) {
    return fb[(size_t)(TG_SCREEN_H - 1 - y) * (size_t)stride_px + (size_t)(TG_SCREEN_W - 1 - x)];
}

static void save_strip(const uint32_t *fb, int stride) {
    for (int dy = 0; dy < PILL_H; dy++)
        for (int dx = 0; dx < TG_SCREEN_W; dx++)
            g_strip_save[(size_t)dy * TG_SCREEN_W + (size_t)dx] = get_px_r180(fb, stride, dx, PILL_Y + dy);
}

static void restore_strip(uint32_t *fb, int stride) {
    for (int dy = 0; dy < PILL_H; dy++)
        for (int dx = 0; dx < TG_SCREEN_W; dx++)
            put_px_r180(fb, stride, dx, PILL_Y + dy, g_strip_save[(size_t)dy * TG_SCREEN_W + (size_t)dx]);
}

static void draw_badge_on_fb(void *addr) {
    if (!__atomic_load_n(&g_badge_active, __ATOMIC_ACQUIRE) ||
        __atomic_load_n(&g_hidden_now, __ATOMIC_RELAXED)) return;
    int tone, bx, by, bw, bh;
    char txt[PILL_MAX_TXT + 1];
    if (pthread_mutex_trylock(&g_badge_mu) != 0) return;
    int active = g_badge.active;
    tone = g_badge.tone;
    bx = g_badge.x; by = g_badge.y; bw = g_badge.w; bh = g_badge.h;
    memcpy(txt, g_badge.text, sizeof txt);
    pthread_mutex_unlock(&g_badge_mu);
    if (!active || !txt[0]) return;

    uint32_t *fb = (uint32_t *)addr;
    int stride = fb_stride_px();
    int r = bh / 2;
    const uint32_t bg = 0xff121822u, border = 0xff3b4758u, fg = 0xffffffffu;
    const uint32_t dot = badge_dot_color(tone);

    for (int dy = 0; dy < bh; dy++) {
        for (int dx = 0; dx < bw; dx++) {
            int cx = dx < r ? r - dx : dx >= bw - r ? dx - (bw - 1 - r) : 0;
            int cy = dy < r ? r - dy : dy >= bh - r ? dy - (bh - 1 - r) : 0;
            int d2 = cx * cx + cy * cy;
            if (d2 > r * r) continue;
            uint32_t c = (dy == 0 || dy == bh - 1 || dx == 0 || dx == bw - 1 || d2 >= (r - 1) * (r - 1)) ? border : bg;
            put_px_r180(fb, stride, bx + dx, by + dy, c);
        }
    }
    int dot_cx = bx + 13, dot_cy = by + bh / 2;
    for (int dy = -4; dy <= 4; dy++)
        for (int dx = -4; dx <= 4; dx++)
            if (dx * dx + dy * dy <= 16)
                put_px_r180(fb, stride, dot_cx + dx, dot_cy + dy, dot);

    int len = (int)strlen(txt);
    int scale = len <= 13 ? 2 : 1;
    int char_w = (5 + 1) * scale;
    int tx = bx + 24;
    int ty = by + (bh - 7 * scale) / 2;
    for (int i = 0; i < len && tx + 5 * scale < bx + bw - 8; i++) {
        uint8_t g[5];
        glyph5x7(txt[i], g);
        for (int col = 0; col < 5; col++) {
            uint8_t bits = g[col];
            for (int row = 0; row < 7; row++) {
                if (!(bits & (1u << row))) continue;
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++)
                        put_px_r180(fb, stride, tx + col * scale + sx, ty + row * scale + sy, fg);
            }
        }
        tx += char_w;
    }
    g_badge_painted = 1;
}

static void recommit_badge_ui(void *arg) {
    (void)arg;
    if (__atomic_load_n(&g_hidden_now, __ATOMIC_RELAXED)) return;
    void *fb = __atomic_load_n(&g_last_fb, __ATOMIC_ACQUIRE);
    if (!fb || !g_real_commit) return;
    int stride = fb_stride_px();
    if (g_strip_valid && g_strip_addr == fb) {
        restore_strip((uint32_t *)fb, stride);
        g_badge_painted = 0;
    } else if (!g_badge_painted) {
        save_strip((const uint32_t *)fb, stride);
        g_strip_addr = fb;
        g_strip_valid = 1;
    }
    draw_badge_on_fb(fb);
    g_real_commit(fb);
}

static void poll_badges(void) {
    int found = 0, tone = TG_TONE_GREY;
    char mod[40] = "", text[PILL_MAX_TXT + 1] = "";
    DIR *d = opendir(TG_PATH_RUN);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.' || !strcmp(e->d_name, "display")) continue;
            char p[300], buf[TG_HOME_STATUS_MAX + 1];
            snprintf(p, sizeof p, "%s/%s/status", TG_PATH_RUN, e->d_name);
            tg_status st;
            if (tg_status_read(p, buf, sizeof buf) == 0) {
                tg_status_parse(buf, &st);
                if (tg_status_writer_alive(&st) && st.tone != TG_TONE_GREY && st.value[0]) {
                    found = 1;
                    tone = st.tone;
                    snprintf(mod, sizeof mod, "%s", e->d_name);
                    snprintf(text, sizeof text, "%s", st.value);
                    break;
                }
            }
        }
        closedir(d);
    }
    int len = (int)strlen(text);
    int scale = len <= 13 ? 2 : 1;
    int bw = 24 + len * (5 + 1) * scale + 10;
    if (bw > TG_SCREEN_W - 12) bw = TG_SCREEN_W - 12;
    if (bw < 96) bw = 96;
    int bx = (TG_SCREEN_W - bw) / 2;

    pthread_mutex_lock(&g_badge_mu);
    int changed = (g_badge.active != found || g_badge.tone != tone ||
                   g_badge.w != bw || strcmp(g_badge.mod, mod) != 0 ||
                   strcmp(g_badge.text, text) != 0);
    g_badge.active = found;
    g_badge.tone = tone;
    g_badge.x = bx; g_badge.y = PILL_Y; g_badge.w = bw; g_badge.h = PILL_H;
    memcpy(g_badge.mod, mod, sizeof mod);
    memcpy(g_badge.text, text, sizeof text);
    pthread_mutex_unlock(&g_badge_mu);
    __atomic_store_n(&g_badge_active, found, __ATOMIC_RELEASE);
    if (changed) {
        TG_LOG(H, TG_INFO, "badge: %s%s%s", found ? mod : "off", found ? " " : "", found ? text : "");
        if (__atomic_load_n(&g_last_fb, __ATOMIC_ACQUIRE))
            api_ui_post(recommit_badge_ui, NULL);
    }
}

static int g_wake = -1;

/* Swipe gesture state (updated on UI thread). */
static int g_swipe_active;
static int g_swipe_fired;
static int g_swipe_start_x;
static int g_swipe_start_y;
static int64_t g_swipe_start_ms;

static int64_t mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void worker_wake(void) {
    uint64_t one = 1;
    if (g_wake >= 0) (void)!write(g_wake, &one, sizeof one);
}

/* ---- ui_post queue (same contract as goggles core.display) ---------------- */

#define UI_QUEUE 16
static struct { void (*fn)(void *); void *arg; } g_uiq[UI_QUEUE];
static int g_uiq_n;
static pthread_mutex_t g_uiq_mu = PTHREAD_MUTEX_INITIALIZER;
static volatile int g_uiq_pending;

static int api_ui_post(void (*fn)(void *), void *arg) {
    if (!fn) return -1;
    pthread_mutex_lock(&g_uiq_mu);
    int ok = g_uiq_n < UI_QUEUE;
    if (ok) { g_uiq[g_uiq_n].fn = fn; g_uiq[g_uiq_n].arg = arg; g_uiq_n++; }
    pthread_mutex_unlock(&g_uiq_mu);
    if (ok) __atomic_store_n(&g_uiq_pending, 1, __ATOMIC_RELEASE);
    return ok ? 0 : -1;
}

/* ---- PLT hooks (lazy lookup: children may inherit LD_PRELOAD) ------------- */

__attribute__((visibility("default"))) void EwBspDisplayCommitBuffer(void *addr) {
    if (!g_real_commit) g_real_commit = (commit_buf_fn)tg_sym_next("EwBspDisplayCommitBuffer", (const void *)EwBspDisplayCommitBuffer);
    if (__atomic_load_n(&g_active, __ATOMIC_ACQUIRE) && addr) {
        if (!g_badge_painted || g_strip_addr != addr) {
            save_strip((const uint32_t *)addr, fb_stride_px());
            g_strip_addr = addr;
            g_strip_valid = 1;
        }
        draw_badge_on_fb(addr);
        __atomic_store_n(&g_last_fb, addr, __ATOMIC_RELEASE);
        __atomic_add_fetch(&g_frames, 1, __ATOMIC_RELAXED);
    }
    if (g_real_commit) g_real_commit(addr);
}

typedef int (*process_signals_fn)(void);
__attribute__((visibility("default"))) int EwProcessSignals(void) {
    static process_signals_fn real;
    if (!real) real = (process_signals_fn)tg_sym_next("EwProcessSignals", (const void *)EwProcessSignals);
    int r = real ? real() : 0;
    if (__atomic_load_n(&g_active, __ATOMIC_ACQUIRE) &&
        __atomic_load_n(&g_uiq_pending, __ATOMIC_ACQUIRE)) {
        pthread_mutex_lock(&g_uiq_mu);
        int n = g_uiq_n;
        __typeof__(g_uiq) q;
        memcpy(q, g_uiq, sizeof q);
        g_uiq_n = 0;
        __atomic_store_n(&g_uiq_pending, 0, __ATOMIC_RELEASE);
        pthread_mutex_unlock(&g_uiq_mu);
        for (int i = 0; i < n; i++) q[i].fn(q[i].arg);
        if (n) r = 1;
    }
    return r;
}

static void trigger_console(const char *how) {
    __atomic_store_n(&g_console_want, 1, __ATOMIC_RELEASE);
    worker_wake();
    TG_LOG(H, TG_INFO, "console gesture: %s", how);
}

static void track_gesture(int type, int x, int y, int finger) {
    if (!__atomic_load_n(&g_console_key, __ATOMIC_RELAXED) || finger > 1) {
        g_swipe_active = 0;
        return;
    }
    int64_t now = mono_ms();
    if (type == 1) { /* down */
        if (x >= SWIPE_START_MIN_X && x < TG_SCREEN_W && y >= 0 && y < TG_SCREEN_H) {
            g_swipe_active = 1;
            g_swipe_fired = 0;
            g_swipe_start_x = x;
            g_swipe_start_y = y;
            g_swipe_start_ms = now;
        } else {
            g_swipe_active = 0;
        }
    } else if (type == 2 || type == 3) { /* move or up */
        if (g_swipe_active && !g_swipe_fired) {
            int dx = g_swipe_start_x - x;
            int dy = abs(y - g_swipe_start_y);
            int64_t dt = now - g_swipe_start_ms;
            if (dt <= SWIPE_MAX_MS && dx >= SWIPE_MIN_DX && dy <= SWIPE_MAX_DY && dx >= 2 * dy) {
                g_swipe_fired = 1;
                trigger_console("swipe left");
            }
        }
        if (type == 3) {
            g_swipe_active = 0;
            g_swipe_fired = 0;
        }
    }
}

typedef int (*get_touch_fn)(int *type, int pos[2], int *finger);
__attribute__((visibility("default"))) int EwBspGetTouchEvent(int *type, int pos[2], int *finger) {
    static get_touch_fn real;
    if (!real) real = (get_touch_fn)tg_sym_next("EwBspGetTouchEvent", (const void *)EwBspGetTouchEvent);
    if (!real) return -1;
    int rc = real(type, pos, finger);
    if (rc != 0 || !__atomic_load_n(&g_active, __ATOMIC_ACQUIRE)) return rc;
    if (__atomic_load_n(&g_hidden_now, __ATOMIC_RELAXED)) {
        __atomic_add_fetch(&g_kf_dropped, 1, __ATOMIC_RELAXED);
        return -1;
    }
    if (type && pos && finger) {
        if (__atomic_load_n(&g_badge_active, __ATOMIC_ACQUIRE)) {
            int x = pos[0], y = pos[1];
            int bx, by, bw, bh, hit = 0;
            char mod[40] = "";
            if (pthread_mutex_trylock(&g_badge_mu) == 0) {
                bx = g_badge.x; by = g_badge.y; bw = g_badge.w; bh = g_badge.h;
                hit = g_badge.active && x >= bx && x < bx + bw && y >= by && y < by + bh;
                if (hit) memcpy(mod, g_badge.mod, sizeof mod);
                pthread_mutex_unlock(&g_badge_mu);
            }
            if (*type == 1 && hit) { g_badge_tap_in = 1; return -1; }
            if (*type == 2 && g_badge_tap_in) return -1;
            if (*type == 3 && g_badge_tap_in) {
                g_badge_tap_in = 0;
                if (hit && mod[0]) {
                    char line[64], prefix[300], path[TG_REQUEST_PATH];
                    int n = snprintf(line, sizeof line, "%s.0\n", mod);
                    snprintf(prefix, sizeof prefix, "%s/%s", TG_PATH_RUN, TG_FILE_LAUNCH);
                    if (n > 0) tg_request_put(prefix, "display", line, (size_t)n, path, sizeof path);
                }
                return -1;
            }
        }
        track_gesture(*type, pos[0], pos[1], *finger);
    }
    return 0;
}

typedef int (*get_key_fn)(int *key, unsigned char *pressed);
__attribute__((visibility("default"))) int EwBspGetKeyCommand(int *key, unsigned char *pressed) {
    static get_key_fn real;
    if (!real) real = (get_key_fn)tg_sym_next("EwBspGetKeyCommand", (const void *)EwBspGetKeyCommand);
    if (!real) return -1;
    int rc = real(key, pressed);
    if (rc != 0 || !__atomic_load_n(&g_active, __ATOMIC_ACQUIRE)) return rc;
    if (__atomic_load_n(&g_hidden_now, __ATOMIC_RELAXED)) {
        __atomic_add_fetch(&g_kf_dropped, 1, __ATOMIC_RELAXED);
        return -1;
    }
    return 0;
}

typedef int (*property_set_fn)(const char *key, const char *value);
__attribute__((visibility("default"))) int property_set(const char *key, const char *value) {
    static property_set_fn real;
    if (!real) real = (property_set_fn)tg_sym_next("property_set", (const void *)property_set);
    if (__atomic_load_n(&g_active, __ATOMIC_ACQUIRE) && key && value && !strcmp(key, "sys.usb.config")) {
        char cur[PROP_VALUE_MAX] = "";
        if (__system_property_get("sys.usb.config", cur) > 0 && !strcmp(cur, "uvc,uac1,adb") &&
            (!strcmp(value, "none") || !strcmp(value, "uvc,uac1,adb"))) {
            TG_LOG(H, TG_INFO, "keeping sys.usb.config=%s (skipped %s bounce)", cur, value);
            return 0;
        }
    }
    return real ? real(key, value) : -1;
}

/* ---- gui_hide lock & screenshots ------------------------------------------ */

static int lease_held(void) {
    int fd = open(g_hide, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    int busy = flock(fd, LOCK_EX | LOCK_NB) < 0 && errno == EWOULDBLOCK;
    if (!busy) flock(fd, LOCK_UN);
    close(fd);
    return busy;
}

static int read_scale(void) {
    char buf[16] = "";
    long n = tgc_read(g_req, buf, sizeof buf);
    int s = n > 0 ? atoi(buf) : 1;
    return (s == 2 || s == 4) ? s : 1;
}

static void screencap_refuse(const char *why) {
    char err[280];
    snprintf(err, sizeof err, "%s.err", g_cap);
    tgc_write_str(err, why);
    TG_LOG(H, TG_WARN, "screencap: %s", why);
}

/* libewrte_gfx_soft_r180 renders the 240x240 framebuffer rotated 180 degrees. */
static void screencap(int scale) {
    const uint32_t *fb = (const uint32_t *)__atomic_load_n(&g_last_fb, __ATOMIC_ACQUIRE);
    if (!fb) {
        screencap_refuse("the UI has not committed a frame yet");
        return;
    }
    int stride_px = fb_stride_px();
    int w = TG_SCREEN_W / scale, h = TG_SCREEN_H / scale;
    uint32_t *out = malloc((size_t)w * (size_t)h * 4);
    if (!out) { screencap_refuse("out of memory"); return; }
    int n = scale * scale;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            unsigned s0 = 0, s1 = 0, s2 = 0, s3 = 0;
            for (int dy = 0; dy < scale; dy++) {
                int sy = TG_SCREEN_H - 1 - (y * scale + dy);
                for (int dx = 0; dx < scale; dx++) {
                    int sx = TG_SCREEN_W - 1 - (x * scale + dx);
                    uint32_t p = fb[(size_t)sy * (size_t)stride_px + (size_t)sx];
                    s0 += p & 255u;
                    s1 += (p >> 8) & 255u;
                    s2 += (p >> 16) & 255u;
                    s3 += (p >> 24) & 255u;
                }
            }
            out[(size_t)y * (size_t)w + (size_t)x] =
                (s0 / (unsigned)n) | ((s1 / (unsigned)n) << 8) |
                ((s2 / (unsigned)n) << 16) | ((s3 / (unsigned)n) << 24);
        }
    }
    if (tgc_write_atomic(g_cap, out, (size_t)w * (size_t)h * 4, 0644) < 0)
        TG_LOG(H, TG_WARN, "screencap write failed");
    free(out);
}

static void *worker(void *arg) {
    (void)arg;
    int64_t next_badge = 0;
    for (;;) {
        if (g_wake >= 0) {
            struct pollfd pfd = { .fd = g_wake, .events = POLLIN };
            poll(&pfd, 1, 50);
            uint64_t v;
            if (pfd.revents & POLLIN) (void)!read(g_wake, &v, sizeof v);
        } else {
            tgc_sleep_ms(50);
        }

        if (__atomic_exchange_n(&g_console_want, 0, __ATOMIC_ACQUIRE)) {
            static const char line[] = "core.settings --console-key\n";
            char prefix[300], path[TG_REQUEST_PATH];
            snprintf(prefix, sizeof prefix, "%s/%s", TG_PATH_RUN, TG_FILE_LAUNCH);
            if (tg_request_put(prefix, "display", line, sizeof line - 1, path, sizeof path) < 0)
                TG_LOG(H, TG_WARN, "console gesture: no launch request: %s", strerror(errno));
        }

        int held = lease_held();
        if (held != g_hidden_now) {
            __atomic_store_n(&g_hidden_now, held, __ATOMIC_RELEASE);
            if (held) {
                tgc_write_str(g_hidden, "alpha=0\n");
                TG_LOG(H, TG_INFO, "stock UI input suppressed (gui_hide held)");
            } else {
                unlink(g_hidden);
                unsigned long kept = __atomic_exchange_n(&g_kf_dropped, 0, __ATOMIC_RELAXED);
                TG_LOG(H, TG_INFO, "stock UI input restored (%lu input events kept)", kept);
            }
        }

        if (!held) {
            int64_t now = mono_ms();
            if (now >= next_badge) {
                next_badge = now + 500;
                poll_badges();
            }
        }

        if (!held && access(g_req, F_OK) == 0) {
            int sc = read_scale();
            unlink(g_req);
            screencap(sc);
        }
    }
    return NULL;
}

/* ---- service & lifecycle -------------------------------------------------- */

static unsigned long api_frames(void) { return __atomic_load_n(&g_frames, __ATOMIC_RELAXED); }
static int api_gui_plane(void) { return 0; }
static int api_gui_hidden(void) { return __atomic_load_n(&g_hidden_now, __ATOMIC_RELAXED); }
static int api_overlay_shown(void) { return 0; }

static const tg_display_api g_api = { api_frames, api_gui_plane, api_gui_hidden, api_ui_post, api_overlay_shown };

__attribute__((visibility("default"))) void tg_mod_changed(int what) {
    if (!(what & TG_CHANGED_CONFIG)) return;
    char value[16];
    int key = H->cfg_get(NULL, "console_key", value, sizeof value) < 0 ||
              (strcmp(value, "0") && strcmp(value, "false") && strcmp(value, "off"));
    __atomic_store_n(&g_console_key, key, __ATOMIC_RELAXED);
}

__attribute__((visibility("default"))) int tg_mod_init(const tg_host *host) {
    H = host;
    char run[256];
    if (H->path(TG_PATH_KIND_RUN, NULL, run, sizeof run) < 0) return -1;
    snprintf(g_hide, sizeof g_hide, "%s/%s", run, strchr(TG_FILE_GUI_HIDE, '/') + 1);
    snprintf(g_hidden, sizeof g_hidden, "%s/%s", run, strchr(TG_FILE_GUI_HIDDEN, '/') + 1);
    snprintf(g_req, sizeof g_req, "%s/%s", run, strchr(TG_FILE_SCREENCAP_REQ, '/') + 1);
    snprintf(g_cap, sizeof g_cap, "%s/%s", run, strchr(TG_FILE_SCREENCAP, '/') + 1);
    tg_mod_changed(TG_CHANGED_CONFIG);
    H->service_register(TG_SERVICE_DISPLAY, TG_DISPLAY_VERSION, &g_api);
    __atomic_store_n(&g_active, 1, __ATOMIC_RELEASE);

    g_wake = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    int r = pthread_create(&t, &a, worker, NULL);
    pthread_attr_destroy(&a);
    if (r != 0) { TG_LOG(H, TG_ERROR, "no worker thread"); return -1; }
    TG_LOG(H, TG_INFO, "DT501 display hooks active (%dx%d)", TG_SCREEN_W, TG_SCREEN_H);
    return 0;
}
