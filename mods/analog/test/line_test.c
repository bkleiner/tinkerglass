// SPDX-License-Identifier: AGPL-3.0-or-later
/* What one line of the picture takes from the others: fine detail must not leak into the line below it (the line comb),
 * and the hue must hold still from line to line on a weak signal, also from a camera whose crystal is off (the
 * burst's phase loop). Synthetic NTSC and PAL over the FM phase stream, as colour_test.c. */
#include "../view/fm_cvbs_demod.c"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FS      15360000.0
static int pal;
static double ppm;                      /* the camera's subcarrier is off by this much */
#define FSC0    (pal ? 4433618.75 : 1e6 * 315.0 / 88.0)
#define FSC     (FSC0 * (1 + ppm * 1e-6))
#define LINE    (pal ? 64e-6 : 227.5 / FSC0)
#define HALVES  (pal ? 625 : 525)       /* half lines a field, times two */
#define ROWS    (pal ? 288 : 240)

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s: ", #c); printf(__VA_ARGS__); puts(""); } } while (0)

static fm_cvbs_demod_t d;
static uint32_t rng;
static double uni(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return ((rng & 0xffffff) + 1) / 16777217.0; }
static double gauss(void) { const double a = uni(); return sqrt(-2 * log(a)) * cos(2 * M_PI * uni()); }

/* The picture: IRE at `us` in the field's line l, wt the subcarrier's phase */
typedef double (*scene_t)(int l, double us, double wt, double v);
static double burst = 1;
static int jumps;
static double jump_at(double t);
static double composite(double t, scene_t scene) {
    const double field = HALVES * LINE / 2, tf = fmod(t, field), h = fmod(t, LINE), us = h * 1e6, wt = 2 * M_PI * FSC * t + (jumps ? jump_at(t) : 0);
    if (tf < 3 * LINE) return fmod(tf, LINE / 2) < 27.1e-6 ? -40 : 0;
    if (us < 4.7) return pal ? -43 : -40;
    const double v = pal && ((long)(t / LINE) & 1) ? -1 : 1;
    if (us > 5.6 && us < 7.8) return pal ? 21.4 * burst * (-cos(wt) - v * sin(wt)) / sqrt(2) : -20 * burst * cos(wt);
    const int l = (int)floor((tf - h) / LINE + 0.75) - 20;
    if (l < 0 || us < 9.6 || us > 62) return 0;
    return scene(l, us, wt, v);
}

/* Decode `fields` fields, hand each after the first `warm` to `use` */
static void run(scene_t scene, double sigma, int fields, int warm, void (*use)(void)) {
    static uint8_t buf[4096];
    fm_cvbs_init(&d, 15360000, 1);
    rng = 0x2468ace1u;
    double phase = 0;
    int f = 0;
    for (long n = 0; f < fields; ) {
        for (int i = 0; i < 4096; i++, n++) {
            phase += -0.3 + 0.858 / 40 * composite(n / FS, scene);
            buf[i] = (uint8_t)(int)lround((phase + (sigma > 0 ? sigma * gauss() : 0)) * 256 / (2 * M_PI));
        }
        if (fm_cvbs_process_phase8(&d, buf, 4096) > 0 && f++ >= warm) use();
    }
}
/* The luma alone: colour is averaged with the line above, on purpose */
static double grey(int y, int x) { const uint32_t p = d.fb[y * CVBS_OUT_W + x]; return 0.299 * (p >> 16 & 255) + 0.587 * (p >> 8 & 255) + 0.114 * (p & 255); }

/* ---- the comb ---- */
static double stripes_hz;
#define EDGE 120
static double stripes_above(int l, double us, double wt, double v) {
    (void)wt; (void)v;
    return l < EDGE ? 45 + 20 * cos(2 * M_PI * stripes_hz * us * 1e-6) : 45;
}
static double row_amp[8];
static int amp_n;
/* Strength of the detail, rows from the last of the stripes on */
static void stripe_rows(void) {
    int e = EDGE - 20;                  /* the decoder's rows begin a few lines elsewhere: the last with half the strength above it */
    double a[60];
    for (int r = 0; r < 60; r++) {
        double m = 0, q = 0;
        for (int x = 200; x < 440; x++) { const double g = grey(e + r, x); m += g / 240; q += g * g / 240; }
        a[r] = sqrt(2 * fmax(0, q - m * m));
    }
    int last = 0;
    const double full = (a[0] + a[1] + a[2] + a[3]) / 4;
    while (last < 50 && a[last + 1] > 0.8 * full) last++;
    for (int r = 0; r < 8; r++) row_amp[r] += a[last + r] / full;
    amp_n++;
}
static void leaks(void) {
    for (stripes_hz = 3.0e6; stripes_hz < 4.0e6; stripes_hz += 0.3e6) {
        memset(row_amp, 0, sizeof row_amp); amp_n = 0;
        run(stripes_above, 0, 14, 8, stripe_rows);
        printf("%s: stripes of %.1f MHz; the rows below have %.2f %.2f %.2f of them\n", pal ? "PAL" : "NTSC", stripes_hz / 1e6,
               row_amp[1] / amp_n, row_amp[2] / amp_n, row_amp[3] / amp_n);
        CHECK(row_amp[1] / amp_n < 0.1 && row_amp[2] / amp_n < 0.1, "detail leaks down");
    }
}

/* ---- the hue ---- */
static double flat(int l, double us, double wt, double v) {
    (void)l; (void)us;
    return 45 + 30 * burst * (cos(2.2) * cos(wt) - v * sin(2.2) * sin(wt));
}
static double hue[40 * 288]; static int hue_n, rows_n;
static void hues(void) {
    for (int y = 8; y < ROWS - 12; y++) {
        double s[3] = { 0, 0, 0 };
        for (int x = 160; x < 480; x++) { const uint32_t p = d.fb[y * CVBS_OUT_W + x]; s[0] += p >> 16 & 255; s[1] += p >> 8 & 255; s[2] += p & 255; }
        for (int c = 0; c < 3; c++) s[c] /= 320;
        const double Y = 0.299 * s[0] + 0.587 * s[1] + 0.114 * s[2], u = 0.492 * (s[2] - Y), v = 0.877 * (s[0] - Y);
        rows_n++;
        if (hypot(u, v) > 8) hue[hue_n++] = atan2(v, u);
    }
}
static void hue_errors(void) {
    static const struct { double sigma, ppm, most, rows; } t[] = {
        { 0.15, 0, 2.6, 0.995 }, { 0.25, 0, 5, 0.99 }, { 0.35, 0, 9, 0.98 }, { 0.15, 30, 2.6, 0.995 }, { 0.25, 30, 5, 0.99 }, { 0.05, 100, 2, 0.995 } };
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
        hue_n = rows_n = 0; ppm = t[i].ppm;
        run(flat, t[i].sigma, 20, 8, hues);
        double c = 0, s = 0, e = 0;
        for (int k = 0; k < hue_n; k++) { c += cos(hue[k]); s += sin(hue[k]); }
        const double mean = atan2(s, c);
        for (int k = 0; k < hue_n; k++) { const double x = remainder(hue[k] - mean, 2 * M_PI); e += x * x; }
        e = sqrt(e / (hue_n ? hue_n : 1)) * 180 / M_PI;
        printf("%s, phase noise %.2f rad, crystal %3.0f ppm off: hue %.1f deg at %.1f +- %.1f, rows in colour %.3f\n",
               pal ? "PAL" : "NTSC", t[i].sigma, ppm, e, mean * 180 / M_PI, e, (double)hue_n / rows_n);
        CHECK(e <= t[i].most, "the hue moves by %.1f deg", e);
        CHECK((double)hue_n / rows_n >= t[i].rows, "colour on %.3f of the rows", (double)hue_n / rows_n);
        CHECK(fabs(mean - 2.2) < (t[i].sigma > 0.3 ? 0.12 : 0.08),   /* FM clicks pull it */
              "the hue itself: %.1f deg, not %.1f", mean * 180 / M_PI, 2.2 * 180 / M_PI);
    }
    ppm = 0;
}

/* ---- what upsets a phase loop: the subcarrier jumps (samples lost on the way, a camera that starts it anew), or the
 * burst goes away. The jumps are in lines 100 and 180 of every field, by 120 and -100 degrees. ---- */
static double jump_at(double t) {
    const double l = fmod(t, HALVES * LINE / 2) / LINE - 20;
    return l < 100 ? 0 : l < 180 ? 2.1 : 0.35;
}
static int bad_after, bad_else, seen;
static void jump_rows(void) {
    for (int y = 8; y < 232; y++) {
        double s[3] = { 0, 0, 0 };
        for (int x = 160; x < 480; x++) { const uint32_t p = d.fb[y * CVBS_OUT_W + x]; s[0] += p >> 16 & 255; s[1] += p >> 8 & 255; s[2] += p & 255; }
        for (int c = 0; c < 3; c++) s[c] /= 320;
        const double Y = 0.299 * s[0] + 0.587 * s[1] + 0.114 * s[2], u = 0.492 * (s[2] - Y), v = 0.877 * (s[0] - Y);
        const int bad = hypot(u, v) < 8 || fabs(remainder(atan2(v, u) - 2.2, 2 * M_PI)) > 0.35;
        const int after = (y >= 96 && y < 112) || (y >= 176 && y < 192);
        if (after) bad_after += bad; else bad_else += bad;
    }
    seen++;
}
static void phase_jumps(void) {
    bad_after = bad_else = seen = 0; jumps = 1;
    run(flat, 0.1, 16, 8, jump_rows);
    jumps = 0;
    printf("%s, the subcarrier jumps twice a field: %.1f rows of a wrong hue after a jump, %.1f elsewhere\n", pal ? "PAL" : "NTSC",
           bad_after / 2.0 / seen, (double)bad_else / seen);
    CHECK(bad_after / 2.0 / seen <= 6 && (double)bad_else / seen < 1, "the loop does not come back");
}
/* The comb on random lines, of all strengths: one checksum for the plain C and for NEON */
static void comb_sum(uint32_t want) {
    uint32_t sum = 2166136261u;
    fm_cvbs_init(&d, 15360000, 1);
    rng = 0x2468ace1u;
    for (int k = 0; k < 4000; k++) {
        static int16_t line[CVBS_LINE_MAX], y[CVBS_LINE_MAX];
        const int si = k / 8 & 1, n = d.yb_n[si], i0 = d.geo_i0[si] + (k & 1), shift = k / 16 % 12;
        for (int i = 0; i < CVBS_LINE_MAX; i++) {
            const int16_t v = (int16_t)(uni() * 65536 - 32768) >> shift;
            line[i] = k & 2 && (i / 40 & 1) ? line[i] : v;      /* parts stay as in the line before */
        }
        d.line_ctr = (uint32_t)k + (k % 50 == 0);               /* and some have no line before */
        const int deg = k % 4;
        comb_luma(&d, si, line + i0, i0, n, (int16_t)(k * 7 % 900), deg & 1 ? 0.6f : 1.0f, deg & 1 ? -0.8f : 0.0f, y);
        for (int i = 0; i < n; i++) sum = (sum ^ (uint16_t)y[i]) * 16777619u;
    }
    CHECK(sum == want, "comb checksum %08x, not %08x", sum, want);
}

int main(int argc, char **argv) {
    comb_sum(0x6c391348u);
    if (argc > 1 && !strcmp(argv[1], "comb")) return puts(fails ? "FAIL" : "ok"), fails != 0;
    for (pal = 0; pal < 2; pal++) { leaks(); hue_errors(); phase_jumps(); }
    puts(fails ? "FAIL" : "ok");
    return fails != 0;
}
