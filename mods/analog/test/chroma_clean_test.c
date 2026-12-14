// SPDX-License-Identifier: AGPL-3.0-or-later
/* clean_chroma_line on synthetic lines: it takes the rainbow off black and white text and the confetti out of
 * the shadows, and leaves the colour of thin, dark and saturated things alone. */
#define CVBS_OUT_YUV
#include "../view/fm_cvbs_demod.c"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s: ", #c); printf(__VA_ARGS__); puts(""); } } while (0)

enum { W = CVBS_OUT_W, CW = W / 2 };
typedef struct { int y, cb, cr; } col_t;
static const col_t SKY = { 200, 128, 128 }, CLOUD = { 235, 128, 128 }, BLACK = { 16, 128, 128 },
                   RED = { 63, 102, 240 }, BLUE = { 32, 240, 118 }, BLUE75 = { 28, 212, 120 };
static uint8_t y[W], above[W], cb[CW], cr[CW];

static void paint(int from, int to, col_t c) {
    for (int x = from; x < to; x++) { y[x] = (uint8_t)c.y; cb[x / 2] = (uint8_t)c.cb; cr[x / 2] = (uint8_t)c.cr; }
}
/* What is left of the colour at pixel x, in percent */
static int kept(int x, col_t c) {
    const int in = abs(c.cb - 128) > abs(c.cr - 128) ? abs(c.cb - 128) : abs(c.cr - 128);
    const int u = abs(cb[x / 2] - 128), v = abs(cr[x / 2] - 128);
    return 100 * (u > v ? u : v) / in;
}

int main(void) {
    /* Bars at both ends of the line too: the NEON loop and the plain one after it */
    static const int at[] = { 100, 322, 628 };
    for (unsigned i = 0; i < sizeof at / sizeof *at; i++) {
        const int x = at[i];
        for (int w = 4; w <= 8; w += 4) for (int bg = 0; bg < 2; bg++) {
            paint(0, W, bg ? CLOUD : SKY); paint(x, x + w, RED);
            clean_chroma_line(y, NULL, cb, cr);
            for (int p = x; p < x + w; p += 2) CHECK(kept(p, RED) >= 70, "red bar of %d at %d, pixel %d: %d %%", w, x, p, kept(p, RED));
        }
    }
    /* The first line of something red below the sky */
    paint(0, W, RED); memset(above, SKY.y, W);
    clean_chroma_line(y, above, cb, cr);
    CHECK(kept(300, RED) >= 98, "red below the sky: %d %%", kept(300, RED));

    /* Saturated dark colours */
    paint(0, W, BLUE); clean_chroma_line(y, NULL, cb, cr);
    CHECK(kept(300, BLUE) >= 98, "blue: %d %%", kept(300, BLUE));
    paint(0, W, BLUE75); clean_chroma_line(y, NULL, cb, cr);
    CHECK(kept(300, BLUE75) >= 98, "75 %% blue: %d %%", kept(300, BLUE75));

    /* Black and white text with a rainbow on it: grey, also where the white is a little below full */
    for (int white = 216; white <= 235; white += 19) {
        paint(0, W, BLACK);
        for (int x = 0; x < W; x++) if (x / 4 & 1) y[x] = (uint8_t)white;
        for (int i = 0; i < CW; i++) { cb[i] = i & 1 ? 190 : 170; cr[i] = i & 1 ? 70 : 90; }
        clean_chroma_line(y, NULL, cb, cr);
        int worst = 0;
        for (int i = 2; i < CW - 2; i++) { const int u = abs(cb[i] - 128), v = abs(cr[i] - 128); worst = u > worst ? u : worst; worst = v > worst ? v : worst; }
        CHECK(worst <= 2, "text of %d: %d left of the rainbow", white, worst);
    }
    /* The edge of a slanted stroke: the black is only in the line above, and not right above */
    paint(0, W, (col_t){ 235, 190, 70 }); memset(above, 235, W);
    for (int x = 0; x < W; x += 6) above[x + 1] = 16;
    memset(y, 220, W);
    clean_chroma_line(y, above, cb, cr);
    CHECK(abs(cb[150] - 128) <= 2 && abs(cr[150] - 128) <= 2 && abs(cb[151] - 128) <= 2, "slanted stroke: %d %d %d", cb[150], cr[150], cb[151]);

    /* Weak colour noise in the shadows */
    for (int i = 0; i < CW; i++) { cb[i] = i & 1 ? 150 : 140; cr[i] = i & 1 ? 110 : 116; }
    memset(y, 18, W);
    clean_chroma_line(y, NULL, cb, cr);
    CHECK(abs(cb[150] - 128) <= 1 && abs(cr[150] - 128) <= 1, "shadow: %d %d", cb[150], cr[150]);

    /* Random lines: one checksum for the plain C and for NEON */
    uint32_t sum = 2166136261u, seed = 1;
    for (int n = 0; n < 2000; n++) {
        static const uint8_t range[4] = { 255, 63, 31, 127 };
        for (int x = 0; x < W; x++) {
            seed = seed * 1103515245u + 12345u;
            y[x] = (uint8_t)(16 + (seed >> 16 & range[n & 3]) * 219 / 255 + (n & 8 && x / 5 & 1 ? 100 : 0));
            above[x] = (uint8_t)(16 + (seed >> 24) * 219 / 255);
            cb[x / 2] = (uint8_t)(seed >> 9); cr[x / 2] = (uint8_t)(seed >> 13);
        }
        clean_chroma_line(y, n & 4 ? above : NULL, cb, cr);
        for (int i = 0; i < CW; i++) sum = ((sum ^ cb[i]) * 16777619u ^ cr[i]) * 16777619u;
    }
    CHECK(sum == 0x05b9cfddu, "checksum %08x", sum);

    puts(fails ? "FAIL" : "ok");
    return fails != 0;
}
