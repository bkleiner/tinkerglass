/*
 * Large 2-level 240x240 touch layout for TG_UI_EW_WAYLAND (DT501).
 * Level 1 (!s->focus && !s->dim_rail): full-width Categories cards (Mods..Info).
 * Level 2 (s->focus || s->dim_rail): full-height scrollable content or mod page
 * with a Back button in the header. Included from draw.c.
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */

#define C_HDR_H 52
#define C_BAR_H 50
#define C_VIEW_TOP (C_HDR_H + 1)
#define C_PAD_X 6
#define C_ITEM_W (TG_UI_W - 2 * C_PAD_X)
#define C_GAP 6
#define C_TAB_CARD_H 62

static int dt_text_center(tg_ui *ui, int font, int x, int w, int y, const char *s, uint32_t color) {
    int tw = tg_ui_text_width(ui, font, s);
    int tx = tw < w ? x + (w - tw) / 2 : x;
    return text_fit(ui, font, tx, y, s, w, color);
}

static void dt_hit_clipped(tg_ui *ui, int x, int y, int w, int h, int zone, int index, int top, int bot) {
    int y0 = y > top ? y : top;
    int y1 = y + h < bot ? y + h : bot;
    if (y1 > y0) ui_hit_add(ui, x, y0, w, y1 - y0, zone, index);
}

static void dt_hit_row_clipped(tg_ui *ui, int x, int y, int w, int h, int index, int top, int bot) {
    dt_hit_clipped(ui, x, y, w, h, TG_UI_ITEM, index, top, bot);
    if (!ui->ctl.w || ui->nhits >= UI_HITS) return;
    int cy0 = ui->ctl.y > top ? ui->ctl.y : top;
    int cy1 = ui->ctl.y + ui->ctl.h < bot ? ui->ctl.y + ui->ctl.h : bot;
    if (cy1 <= cy0) return;
    ui_hit ctl = ui->ctl;
    ctl.y = cy0;
    ctl.h = cy1 - cy0;
    ctl.t.zone = TG_UI_ITEM;
    ctl.t.index = index;
    ui->hits[ui->nhits++] = ctl;
}

static void dt_chip(tg_ui *ui, int x, int y, int w, int h, const char *text, uint32_t fg, uint32_t bg) {
    tg_ui_rect(ui, x, y, w, h, h / 2, bg);
    int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
    dt_text_center(ui, TG_FONT_SMALL, x + 5, w - 10, y + (h - sh) / 2, text, fg);
}

static int dt_chip_w(tg_ui *ui, const char *text, int limit) {
    int w = tg_ui_text_width(ui, TG_FONT_SMALL, text) + 14;
    return w < limit ? w : limit;
}

static void dt_dot(tg_ui *ui, int x, int y, int d, uint32_t c) {
    tg_ui_rect(ui, x, y, d, d, d / 2, c);
}

static void dt_row_shell(tg_ui *ui, pb r, int focused, int danger) {
    tg_ui_rect(ui, r.x, r.y, r.w, r.h, 14, focused ? C_PANE_SEL : C_PANE_TILE);
    if (focused) {
        uint32_t e = danger ? C_DANGER : C_ACCENT;
        tg_ui_outline(ui, r.x, r.y, r.w, r.h, 14, 2, e);
        tg_ui_rect(ui, r.x + 2, r.y + (r.h - 30) / 2, 4, 30, 2, e);
    } else if (danger) {
        tg_ui_outline(ui, r.x, r.y, r.w, r.h, 14, 1, 0x66ff6b6b);
    } else {
        edge(ui, r.x, r.y, r.w, r.h, 14, 1, 0x16ffffff, 0);
    }
}

static int dt_toggle(tg_ui *ui, int x_end, int y, int on) {
    const int sw = 54, sh = 30;
    int x = x_end - sw;
    if (on) {
        tg_ui_rect(ui, x, y, sw, sh, sh / 2, C_ACCENT);
        tg_ui_rect(ui, x + sw - sh + 3, y + 3, sh - 6, sh - 6, (sh - 6) / 2, C_ACCENT_INK);
    } else {
        tg_ui_rect(ui, x, y, sw, sh, sh / 2, C_OFF);
        tg_ui_outline(ui, x, y, sw, sh, sh / 2, 2, C_MUTED);
        tg_ui_rect(ui, x + 4, y + 4, sh - 8, sh - 8, (sh - 8) / 2, C_MUTED);
    }
    return sw;
}

static int dt_item_h(const tg_ui_item *it) {
    switch (it->kind) {
    case TG_ITEM_HEADER: return 28;
    case TG_ITEM_NOTE: return 32;
    case TG_ITEM_HERO: return 92;
    case TG_ITEM_LIVE:
    case TG_ITEM_ROW: return 48;
    case TG_ITEM_METER: return it->max > it->min ? 84 : 74;
    case TG_ITEM_ALERT: return 48;
    case TG_ITEM_LOG: return 48;
    case TG_ITEM_FILTER: return 40;
    case TG_ITEM_CHOICE:
    case TG_ITEM_PICKER: return 80;
    case TG_ITEM_SLIDER: return 82;
    case TG_ITEM_TOGGLE:
        return it->detail && *it->detail ? 76 : 64;
    case TG_ITEM_SUBMENU:
    case TG_ITEM_ACTION:
    case TG_ITEM_TILE:
        return it->detail && *it->detail ? 76 : 62;
    default: return 62;
    }
}

static int dt_item_gap(const tg_ui_item *it) {
    switch (it->kind) {
    case TG_ITEM_HEADER: return 2;
    case TG_ITEM_LOG:
    case TG_ITEM_ALERT:
    case TG_ITEM_ROW: return 4;
    default: return C_GAP;
    }
}

static int dt_next_row(const tg_ui_item *items, int n, int i) {
    int kind = items[i++].kind;
    if (kind == TG_ITEM_FILTER) while (i < n && items[i].kind == TG_ITEM_FILTER) i++;
    return i;
}

static void dt_draw_hero(tg_ui *ui, const tg_ui_item *it, pb r, int focused) {
    dt_row_shell(ui, r, focused, 0);
    int lx = r.x + 12, rx = r.x + r.w - 10;
    int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
    if (it->icon) {
        tg_icon(ui, it->icon, lx, r.y + 8, 22, it->level, it->dot ? it->dot : C_ACCENT);
        lx += 28;
    } else if (it->dot) {
        dt_dot(ui, lx, r.y + 13, 12, it->dot);
        lx += 18;
    }
    if (it->tag && *it->tag) {
        int cw = dt_chip_w(ui, it->tag, r.w / 2);
        dt_chip(ui, rx - cw, r.y + 8, cw, 22, it->tag, C_ACCENT, C_ACCENT_DEEP);
        rx -= cw + 6;
    }
    text_fit(ui, TG_FONT_SMALL, lx, r.y + 8, it->label ? it->label : "", rx - lx, C_MUTED);
    text_fit(ui, TG_FONT_TITLE, r.x + 12, r.y + 32, it->value ? it->value : "", r.w - 24, C_TEXT);
    if (it->detail && *it->detail)
        text_fit(ui, TG_FONT_SMALL, r.x + 12, r.y + r.h - sh - 6, it->detail, r.w - 24, C_MUTED);
}

static void dt_draw_reading(tg_ui *ui, const tg_ui_item *it, pb r, int focused) {
    int slim = it->kind == TG_ITEM_ROW;
    if (!slim) dt_row_shell(ui, r, focused, 0);
    int lx = r.x + 10, rx = r.x + r.w - 10;
    int size = 20;
    if (it->icon) {
        tg_icon(ui, it->icon, lx, r.y + (r.h - size) / 2, size, it->level, it->dot ? it->dot : C_MUTED);
        lx += size + 8;
    } else if (it->dot) {
        dt_dot(ui, lx, r.y + (r.h - 10) / 2, 10, it->dot);
        lx += 16;
    }
    if (it->tag && *it->tag) {
        int tw = dt_chip_w(ui, it->tag, r.w / 3);
        dt_chip(ui, rx - tw, r.y + (r.h - 22) / 2, tw, 22, it->tag, C_ACCENT, C_ACCENT_DEEP);
        rx -= tw + 6;
    }
    int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
    int vw = it->value ? tg_ui_text_width(ui, TG_FONT_SMALL, it->value) : 0;
    int vmax = (rx - lx) / 2;
    if (vw > vmax) vw = vmax;
    if (vw > 0) text_fit(ui, TG_FONT_SMALL, rx - vw, r.y + (r.h - sh) / 2, it->value, vw, C_MUTED);
    int font = slim ? TG_FONT_SMALL : TG_FONT_BODY;
    int lh = tg_ui_line_height(ui, font);
    text_fit(ui, font, lx, r.y + (r.h - lh) / 2, it->label ? it->label : "", rx - vw - (vw ? 8 : 0) - lx, C_TEXT);
}

static void dt_draw_meter(tg_ui *ui, const tg_ui_item *it, pb r) {
    tg_ui_rect(ui, r.x, r.y, r.w, r.h, 14, C_PANE_TILE);
    edge(ui, r.x, r.y, r.w, r.h, 14, 1, 0x16ffffff, 0);
    int lx = r.x + 10, rx = r.x + r.w - 10;
    int bar = it->max > it->min;
    int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
    int lh = tg_ui_line_height(ui, TG_FONT_STRONG);
    if (it->icon) {
        tg_ui_rect(ui, lx, r.y + (r.h - 36) / 2, 36, 36, 10, C_PANE_CHIP);
        tg_icon(ui, it->icon, lx + 8, r.y + (r.h - 20) / 2, 20, it->level, C_ACCENT);
        lx += 44;
    }
    int ty = r.y + (bar ? 7 : 10);
    const char *label = it->label ? it->label : "";
    int lw = tg_ui_text_width(ui, TG_FONT_SMALL, label);
    int lmax = (rx - lx) * 2 / 5;
    if (lw > lmax) lw = lmax;
    text_fit(ui, TG_FONT_SMALL, lx, ty + (lh - sh) / 2, label, lw, C_MUTED);
    int vw = it->value ? tg_ui_text_width(ui, TG_FONT_STRONG, it->value) : 0;
    int vmax = rx - lx - lw - 6;
    if (vw > vmax) vw = vmax;
    if (vw > 0) text_fit(ui, TG_FONT_STRONG, rx - vw, ty, it->value, vw, C_TEXT);
    if (it->detail && *it->detail)
        text_fit(ui, TG_FONT_SMALL, lx, ty + lh, it->detail, rx - lx, C_MUTED);
    if (bar) {
        int bw = rx - lx, bh = 8, by = r.y + r.h - bh - 8;
        int p = it->pos < it->min ? it->min : it->pos > it->max ? it->max : it->pos;
        int fill = (int)(((int64_t)p - it->min) * bw / ((int64_t)it->max - it->min));
        tg_ui_rect(ui, lx, by, bw, bh, bh / 2, C_OFF);
        if (fill > 0) tg_ui_rect(ui, lx, by, fill < bh ? bh : fill, bh, bh / 2, it->dot ? it->dot : C_ACCENT);
    }
}

static void dt_draw_alert(tg_ui *ui, const tg_ui_item *it, pb r, int focused) {
    tg_ui_rect(ui, r.x, r.y, r.w, r.h, 10, C_DIAGNOSTIC_BG);
    tg_ui_rect(ui, r.x + 2, r.y + 6, 3, r.h - 12, 2, C_DANGER);
    if (focused) tg_ui_outline(ui, r.x, r.y, r.w, r.h, 10, 2, C_ACCENT);
    int bw = dt_chip_w(ui, "ERR", 52);
    dt_chip(ui, r.x + 9, r.y + (r.h - 26) / 2, bw, 26, "ERR", C_DANGER, 0xff281617u);
    int lh = tg_ui_line_height(ui, TG_FONT_TITLE);
    int cw = tg_ui_text_width(ui, TG_FONT_TITLE, "›");
    int tx = r.x + r.w - 9 - cw;
    tg_ui_text(ui, TG_FONT_TITLE, tx, r.y + (r.h - lh) / 2 - 1, "›", focused ? C_ACCENT : C_MUTED);
    int lx = r.x + 9 + bw + 7;
    int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
    text_fit(ui, TG_FONT_SMALL, lx, r.y + (r.h - sh) / 2, it->label ? it->label : "", tx - 6 - lx, 0xffffb4b4u);
}

static void dt_draw_log(tg_ui *ui, const tg_ui_item *it, pb r, int focused) {
    int lvl = it->level;
    uint32_t lc = lvl == 2 ? C_DANGER : lvl == 1 ? TG_UI_DOT_AMBER : C_LOG_BG;
    uint32_t tc = lvl ? C_DIAGNOSTIC_TEXT : C_LOG_TEXT;
    if (lvl) {
        tg_ui_rect(ui, r.x, r.y, r.w, r.h, 10, C_DIAGNOSTIC_BG);
        tg_ui_rect(ui, r.x + 2, r.y + 6, 3, r.h - 12, 2, lc);
    } else {
        tg_ui_rect(ui, r.x, r.y, r.w, r.h, 10, C_PANE_TILE);
    }
    if (focused) tg_ui_outline(ui, r.x, r.y, r.w, r.h, 10, 2, C_ACCENT);
    int mh = tg_ui_line_height(ui, TG_FONT_MONO), ty = r.y + (r.h - mh) / 2;
    const char *tag = lvl == 2 ? "ERR" : lvl == 1 ? "WRN" : "INF";
    int bw = tg_ui_text_width(ui, TG_FONT_MONO, tag) + 12;
    tg_ui_rect(ui, r.x + 8, r.y + (r.h - 26) / 2, bw, 26, 7, lc);
    tg_ui_text(ui, TG_FONT_MONO, r.x + 14, ty, tag, lvl ? ORIGINAL.color[TG_PAL_ACCENT_INK] : C_TEXT);
    int tx = r.x + 8 + bw + 7;
    text_fit(ui, TG_FONT_MONO, tx, ty, it->label ? it->label : "", r.x + r.w - 8 - tx, tc);
}

static void dt_draw_strip(tg_ui *ui, const tg_ui_item *items, int n, pb r, int sel, int focus, int at, int top, int bot) {
    const int gap = 4;
    int w = (r.w - gap * (n - 1)) / n;
    int h = 36, y = r.y + (r.h - h) / 2;
    int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
    for (int i = 0; i < n; i++) {
        int x = r.x + i * (w + gap);
        tg_ui_rect(ui, x, y, w, h, h / 2, C_PANE_CHIP);
        tg_ui_outline(ui, x, y, w, h, h / 2, 1, (i == sel && focus) ? C_ACCENT : C_LINE);
        text_fit(ui, TG_FONT_SMALL, x + 9, y + (h - sh) / 2, items[i].label ? items[i].label : "", w - 24, C_TEXT);
        int tx = x + w - 13, ty = y + h / 2 - 2;
        for (int j = 0; j < 4; j++) tg_ui_rect(ui, tx + j, ty + j, 7 - 2 * j, 1, 0, C_MUTED);
        dt_hit_clipped(ui, x, y, w, h, TG_UI_ITEM, at + i, top, bot);
    }
}

static void dt_pane_row(tg_ui *ui, const tg_ui_item *it, pb r, int focused) {
    ui->ctl.w = 0;
    if (it->kind == TG_ITEM_HEADER) {
        int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
        int w = text_fit(ui, TG_FONT_SMALL, r.x + 4, r.y + (r.h - sh) / 2, it->label ? it->label : "", r.w - 8, C_ACCENT);
        int ly = r.y + r.h / 2;
        if (r.x + w + 10 < r.x + r.w - 4)
            tg_ui_rect(ui, r.x + w + 10, ly, r.w - w - 14, 1, 0, C_LINE);
        return;
    }
    if (it->kind == TG_ITEM_NOTE) {
        int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
        text_fit(ui, TG_FONT_SMALL, r.x + 6, r.y + (r.h - sh) / 2, it->label ? it->label : "", r.w - 12, C_MUTED);
        return;
    }
    if (it->kind == TG_ITEM_HERO) { dt_draw_hero(ui, it, r, focused); return; }
    if (it->kind == TG_ITEM_LIVE || it->kind == TG_ITEM_ROW) { dt_draw_reading(ui, it, r, focused); return; }
    if (it->kind == TG_ITEM_METER) { dt_draw_meter(ui, it, r); return; }
    if (it->kind == TG_ITEM_ALERT) { dt_draw_alert(ui, it, r, focused); return; }
    if (it->kind == TG_ITEM_LOG) { dt_draw_log(ui, it, r, focused); return; }

    dt_row_shell(ui, r, focused, it->danger);
    int lx = r.x + 12, rx = r.x + r.w - 12;
    int lh = tg_ui_line_height(ui, TG_FONT_STRONG);
    int sh = tg_ui_line_height(ui, TG_FONT_SMALL);

    if (it->kind == TG_ITEM_SLIDER) {
        const char *v = it->value ? it->value : "";
        int vw = tg_ui_text_width(ui, TG_FONT_STRONG, v);
        if (vw > r.w / 2 - 14) vw = r.w / 2 - 14;
        text_fit(ui, TG_FONT_STRONG, rx - vw, r.y + 8, v, vw, focused ? C_ACCENT : C_TEXT);
        text_fit(ui, focused ? TG_FONT_STRONG : TG_FONT_BODY, lx, r.y + 8,
                 it->label ? it->label : "", rx - vw - 8 - lx, C_TEXT);
        int bx = r.x + 14, bw = r.w - 28, bh = 10, by = r.y + r.h - 24;
        int64_t span = (int64_t)it->max - it->min;
        int p = it->pos < it->min ? it->min : it->pos > it->max ? it->max : it->pos;
        int fill = span > 0 ? (int)(((int64_t)p - it->min) * bw / span) : 0;
        tg_ui_rect(ui, bx, by, bw, bh, bh / 2, C_OFF);
        if (fill > 0) tg_ui_rect(ui, bx, by, fill < bh ? bh : fill, bh, bh / 2, C_ACCENT);
        tg_ui_rect(ui, bx + fill - 12, by + bh / 2 - 12, 24, 24, 12, focused ? C_ACCENT : C_LOG_TEXT);
        ui->ctl = (ui_hit){ bx - TRACK_PAD, r.y + r.h - 40, bw + 2 * TRACK_PAD, 40, { .part = TG_UI_TRACK } };
        return;
    }

    if (it->kind == TG_ITEM_CHOICE) {
        int tagw = it->tag && *it->tag ? dt_chip_w(ui, it->tag, 58) + 6 : 0;
        int lw = text_fit(ui, focused ? TG_FONT_STRONG : TG_FONT_BODY, lx, r.y + 7,
                          it->label ? it->label : "", rx - lx - tagw, C_TEXT);
        if (tagw) dt_chip(ui, lx + lw + 6, r.y + 7 + (lh - 22) / 2, tagw - 6, 22, it->tag, C_MUTED, C_PANE_CHIP);
        int cy = r.y + 37, ch = 36, aw = 40;
        tg_ui_rect(ui, lx, cy, rx - lx, ch, ch / 2, C_PANE_CHIP);
        tg_ui_outline(ui, lx, cy, rx - lx, ch, ch / 2, 1, focused ? C_ACCENT : C_LINE);
        int tl = tg_ui_line_height(ui, TG_FONT_TITLE);
        dt_text_center(ui, TG_FONT_TITLE, lx, aw, cy + (ch - tl) / 2 - 1, "‹", focused ? C_ACCENT : C_MUTED);
        dt_text_center(ui, TG_FONT_TITLE, rx - aw, aw, cy + (ch - tl) / 2 - 1, "›", focused ? C_ACCENT : C_MUTED);
        dt_text_center(ui, TG_FONT_STRONG, lx + aw, rx - lx - 2 * aw, cy + (ch - lh) / 2,
                       it->value ? it->value : "", focused ? C_ACCENT : C_TEXT);
        ui->ctl = (ui_hit){ r.x, r.y + 35, r.w / 2, r.h - 35, { .part = TG_UI_PREV } };
        return;
    }

    if (it->kind == TG_ITEM_PICKER) {
        int tagw = it->tag && *it->tag ? dt_chip_w(ui, it->tag, 58) + 6 : 0;
        int lw = text_fit(ui, focused ? TG_FONT_STRONG : TG_FONT_BODY, lx, r.y + 7,
                          it->label ? it->label : "", rx - lx - tagw, C_TEXT);
        if (tagw) dt_chip(ui, lx + lw + 6, r.y + 7 + (lh - 22) / 2, tagw - 6, 22, it->tag, C_MUTED, C_PANE_CHIP);
        int cy = r.y + 37, ch = 36;
        tg_ui_rect(ui, lx, cy, rx - lx, ch, 10, C_PANE_CHIP);
        tg_ui_outline(ui, lx, cy, rx - lx, ch, 10, 1, focused ? C_ACCENT : C_MUTED);
        text_fit(ui, TG_FONT_SMALL, lx + 12, cy + (ch - sh) / 2, it->value ? it->value : "",
                 rx - lx - 34, focused ? C_ACCENT : C_TEXT);
        int tx = rx - 18, ty = cy + ch / 2 - 3;
        for (int k = 0; k < 6; k++) tg_ui_rect(ui, tx + k, ty + k, 11 - 2 * k, 1, 0, focused ? C_ACCENT : C_MUTED);
        return;
    }

    if (it->icon) {
        tg_icon(ui, it->icon, lx, r.y + (r.h - 22) / 2, 22, it->level, it->danger ? C_DANGER : C_MUTED);
        lx += 30;
    }

    int vw = 0;
    switch (it->kind) {
    case TG_ITEM_TOGGLE:
        vw = dt_toggle(ui, rx, r.y + (r.h - 30) / 2, it->value && *it->value == '1');
        break;
    case TG_ITEM_SUBMENU:
    case TG_ITEM_TILE: {
        int tl = tg_ui_line_height(ui, TG_FONT_TITLE), cw = tg_ui_text_width(ui, TG_FONT_TITLE, "›");
        tg_ui_text(ui, TG_FONT_TITLE, rx - cw, r.y + (r.h - tl) / 2 - 1, "›", focused ? C_ACCENT : C_MUTED);
        vw = cw;
        if (it->value && *it->value) {
            int tw = tg_ui_text_width(ui, TG_FONT_SMALL, it->value), max = r.w / 3;
            if (tw > max) tw = max;
            text_fit(ui, TG_FONT_SMALL, rx - cw - 6 - tw, r.y + (r.h - sh) / 2, it->value, tw, C_MUTED);
            vw += 6 + tw;
        }
        break;
    }
    case TG_ITEM_ACTION: {
        int tl = tg_ui_line_height(ui, TG_FONT_TITLE), cw = tg_ui_text_width(ui, TG_FONT_TITLE, "›");
        tg_ui_text(ui, TG_FONT_TITLE, rx - cw, r.y + (r.h - tl) / 2 - 1, "›", focused ? C_ACCENT : C_MUTED);
        vw = cw;
        break;
    }
    default: break;
    }

    int has_detail = it->detail && *it->detail;
    int ty = has_detail ? r.y + 9 : r.y + (r.h - lh) / 2;
    if (it->dot) { dt_dot(ui, lx, ty + (lh - 10) / 2, 10, it->dot); lx += 16; }
    int maxw = rx - vw - (vw ? 8 : 0) - lx;
    int tagw = it->tag && *it->tag && it->kind != TG_ITEM_TOGGLE ? dt_chip_w(ui, it->tag, 58) + 6 : 0;
    int lmax = maxw - tagw;
    if (lmax < 36) { tagw = 0; lmax = maxw; }
    int lw = text_fit(ui, focused ? TG_FONT_STRONG : TG_FONT_BODY, lx, ty,
                      it->label ? it->label : "", lmax, it->danger ? C_DANGER : C_TEXT);
    if (tagw) dt_chip(ui, lx + lw + 6, ty + (lh - 22) / 2, tagw - 6, 22, it->tag, C_MUTED, C_PANE_CHIP);
    if (has_detail) text_fit(ui, TG_FONT_SMALL, lx, r.y + r.h - sh - 8, it->detail, maxw, C_MUTED);
}

static void dt_draw_bar(tg_ui *ui, const tg_ui_item *it, pb r, int focused) {
    int n = it->value ? atoi(it->value) : 0, dirty = n > 0;
    uint32_t bg = !dirty ? C_PANE_TILE : focused ? C_ACCENT : C_ACCENT_DEEP;
    uint32_t fg = !dirty ? C_MUTED : focused ? C_ACCENT_INK : C_ACCENT;
    int lh = tg_ui_line_height(ui, TG_FONT_STRONG);
    tg_ui_rect(ui, r.x, r.y, r.w, r.h, 12, bg);
    edge(ui, r.x, r.y, r.w, r.h, 12, 1, dirty ? C_ACCENT : C_LINE, 0);
    dt_dot(ui, r.x + 12, r.y + (r.h - 10) / 2, 10, dirty ? (focused ? C_ACCENT_INK : C_ACCENT) : C_MUTED);
    int cw = dirty && it->value ? dt_chip_w(ui, it->value, 40) : 0;
    text_fit(ui, TG_FONT_STRONG, r.x + 30, r.y + (r.h - lh) / 2, it->label ? it->label : "",
             r.w - 40 - cw, fg);
    if (cw) dt_chip(ui, r.x + r.w - 10 - cw, r.y + (r.h - 26) / 2, cw, 26, it->value,
                    focused ? C_ACCENT : C_ACCENT_INK, focused ? C_ACCENT_INK : C_ACCENT);
}

static void dt_draw_header(tg_ui *ui, const tg_ui_screen *s, int at_root) {
    tg_ui_rect(ui, 0, 0, TG_UI_W, C_HDR_H, 0, C_RAIL);
    tg_ui_rect(ui, 0, C_HDR_H - 1, TG_UI_W, 1, 0, C_LINE);

    int tl = tg_ui_line_height(ui, TG_FONT_TITLE);
    /* Close button (TG_UI_NOWHERE exits settings.c cleanly, applying pending edits) */
    tg_ui_rect(ui, 192, 4, 44, 44, 12, C_PANE_CHIP);
    edge(ui, 192, 4, 44, 44, 12, 1, C_LINE, 0);
    dt_text_center(ui, TG_FONT_TITLE, 192, 44, 4 + (44 - tl) / 2 - 1, "×", C_MUTED);
    ui_hit_add(ui, 188, 0, 52, C_HDR_H, TG_UI_NOWHERE, 0);

    if (at_root) {
        brand_mark(ui, 8, 15, 22);
        text_fit(ui, TG_FONT_TITLE, 46, (C_HDR_H - tl) / 2 - 1, "tinkerglass", 142, C_TEXT);
        return;
    }

    tg_ui_rect(ui, 4, 4, 44, 44, 12, C_ACCENT_DEEP);
    tg_ui_outline(ui, 4, 4, 44, 44, 12, 1, C_ACCENT);
    dt_text_center(ui, TG_FONT_TITLE, 4, 44, 4 + (44 - tl) / 2 - 1, "‹", C_ACCENT);
    ui_hit_add(ui, 0, 0, 52, C_HDR_H, TG_UI_CUSTOM, UI_HIT_BACK);

    int tx = 54, tend = 188;
    if (s->head.note && *s->head.note) {
        int nw = tg_ui_text_width(ui, TG_FONT_SMALL, s->head.note) + 16;
        if (nw > 112) nw = 112;
        int nx = tend - nw, ny = 10;
        tg_ui_rect(ui, nx, ny, nw, 32, 16, s->head.note_failed ? C_FAIL : C_ACCENT);
        int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
        dt_text_center(ui, TG_FONT_SMALL, nx + 6, nw - 12, ny + (32 - sh) / 2, s->head.note,
                       s->head.note_failed ? ORIGINAL.color[TG_PAL_ACCENT_INK] : C_ACCENT_INK);
        tend = nx - 6;
    }
    text_fit(ui, TG_FONT_TITLE, tx, (C_HDR_H - tl) / 2 - 1, s->head.title ? s->head.title : "", tend - tx, C_TEXT);
}

static void dt_draw_scrollbar(tg_ui *ui, int view_h, int total_h) {
    if (ui->scroll_max <= 0 || view_h <= 20 || total_h <= view_h) return;
    int track_y = C_VIEW_TOP + 4, track_h = view_h;
    int thumb_h = track_h * view_h / total_h;
    if (thumb_h < 22) thumb_h = 22;
    int thumb_y = track_y + (track_h - thumb_h) * ui->scroll_px / ui->scroll_max;
    tg_ui_rect(ui, TG_UI_W - 4, thumb_y, 3, thumb_h, 1, C_MUTED);
}

void tg_ui_message(tg_ui *ui, const char *title, const char *text) {
    ui_state_message(ui, title, text);
    ui->nhits = 0;
    tg_ui_gradient(ui, C_BG_TOP, C_BG_BOTTOM);
    brand_mark(ui, (TG_UI_W - 61) / 2, 42, 40);
    int th = tg_ui_line_height(ui, TG_FONT_TITLE);
    dt_text_center(ui, TG_FONT_TITLE, 10, TG_UI_W - 20, 96, title ? title : "", C_TEXT);
    if (text && *text) {
        int start[6], len[6];
        int nl = wrap_all(ui, TG_FONT_SMALL, text, TG_UI_W - 24, start, len);
        if (nl > 3) nl = 3;
        int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
        for (int i = 0; i < nl; i++) {
            char buf[256];
            int k = len[i] < 255 ? len[i] : 255;
            memcpy(buf, text + start[i], (size_t)k);
            buf[k] = 0;
            dt_text_center(ui, TG_FONT_SMALL, 10, TG_UI_W - 20, 96 + th + 8 + i * sh, buf, C_MUTED);
        }
    }
}

int tg_ui_pane_more(tg_ui *ui) { return ui->pane_more; }

void tg_ui_pane(tg_ui *ui, const tg_ui_screen *s) {
    ui_state_pane(ui, s);
#ifdef TG_HOST
    pane_text(s);
#endif
    int at_root = !s->focus && !s->dim_rail;
    uint64_t key = mix(mix(mix(17, (uint32_t)s->focus), (uint32_t)s->tab), (uint32_t)s->dim_rail);
    for (const char *p = s->head.title ? s->head.title : ""; *p; p++) key = mix(key, (unsigned char)*p);
    if (key != ui->scroll_key) {
        ui->scroll_key = key;
        ui->scroll_px = 0;
    }

    int bar_index = (!at_root && s->n && s->items[s->n - 1].kind == TG_ITEM_BAR) ? s->n - 1 : -1;
    int content_bot = bar_index >= 0 ? TG_UI_H - C_BAR_H - 4 : TG_UI_H;
    int view_h = content_bot - C_VIEW_TOP - 8;

    ui->nhits = 0;
    ui->direct = 0;
    ui->row_box_ok = 0;
    ui->clip = (ui_box){ 0, 0, TG_UI_W, TG_UI_H };
    tg_ui_gradient(ui, C_BG_TOP, C_BG_BOTTOM);
    ui_hit_add(ui, 0, 0, TG_UI_W, TG_UI_H, TG_UI_CARD, 0);

    int total_h = 0;
    const ui_box saved_clip = ui->clip;

    if (at_root) {
        int count = s->ntabs > 8 ? 8 : s->ntabs;
        int first_tab = (count == 5 && s->tabs[0].icon == TG_ICON_HOME) ? 1 : 0;
        int visible = count - first_tab;
        for (int i = 0; i < visible; i++) total_h += C_TAB_CARD_H + (i + 1 < visible ? C_GAP : 0);
        ui->scroll_max = total_h > view_h ? total_h - view_h : 0;
        if (ui->scroll_px > ui->scroll_max) ui->scroll_px = ui->scroll_max;
        if (ui->scroll_px < 0) ui->scroll_px = 0;
        ui->pane_more = ui->scroll_px < ui->scroll_max;

        ui->clip = (ui_box){ 0, C_VIEW_TOP, TG_UI_W, content_bot };
        int lh = tg_ui_line_height(ui, TG_FONT_STRONG);
        int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
        int tl = tg_ui_line_height(ui, TG_FONT_TITLE);
        int y = C_VIEW_TOP + 4 - ui->scroll_px;
        for (int i = first_tab; i < count; i++) {
            const tg_ui_tab *t = &s->tabs[i];
            pb r = { C_PAD_X, y, C_ITEM_W, C_TAB_CARD_H };
            if (y + r.h > C_VIEW_TOP && y < content_bot) {
                int active = i == s->tab;
                dt_row_shell(ui, r, active, 0);
                tg_icon(ui, t->icon, r.x + 14, r.y + (r.h - 24) / 2, 24, 4, active ? C_ACCENT : C_MUTED);
                int rx = r.x + r.w - 10;
                int cw = tg_ui_text_width(ui, TG_FONT_TITLE, "›");
                tg_ui_text(ui, TG_FONT_TITLE, rx - cw, r.y + (r.h - tl) / 2 - 1, "›", active ? C_ACCENT : C_MUTED);
                rx -= cw + 6;
                if (t->dot) {
                    dt_dot(ui, rx - 12, r.y + (r.h - 12) / 2, 12, t->dot);
                    rx -= 18;
                }
                if (t->value && *t->value) {
                    int vw = tg_ui_text_width(ui, TG_FONT_SMALL, t->value);
                    if (vw > 54) vw = 54;
                    text_fit(ui, TG_FONT_SMALL, rx - vw, r.y + (r.h - sh) / 2, t->value, vw,
                             active ? C_ACCENT : C_MUTED);
                    rx -= vw + 6;
                }
                text_fit(ui, TG_FONT_STRONG, r.x + 46, r.y + (r.h - lh) / 2,
                         t->label ? t->label : "", rx - (r.x + 46), active ? C_ACCENT : C_TEXT);
                dt_hit_clipped(ui, r.x, r.y, r.w, r.h, TG_UI_TAB, i, C_VIEW_TOP, content_bot);
            }
            y += C_TAB_CARD_H + C_GAP;
        }
        ui->clip = saved_clip;
    } else {
        int rows = bar_index >= 0 ? bar_index : s->n;
        for (int i = 0; i < rows; i = dt_next_row(s->items, rows, i)) {
            total_h += dt_item_h(&s->items[i]);
            if (dt_next_row(s->items, rows, i) < rows) total_h += dt_item_gap(&s->items[i]);
        }
        ui->scroll_max = total_h > view_h ? total_h - view_h : 0;
        if (ui->scroll_px > ui->scroll_max) ui->scroll_px = ui->scroll_max;
        if (ui->scroll_px < 0) ui->scroll_px = 0;
        ui->pane_more = ui->scroll_px < ui->scroll_max;

        ui->clip = (ui_box){ 0, C_VIEW_TOP, TG_UI_W, content_bot };
        int sel = s->focus && !s->scroll ? s->sel : -1;
        int y = C_VIEW_TOP + 4 - ui->scroll_px;
        for (int i = 0; i < rows; ) {
            int next = dt_next_row(s->items, rows, i);
            int k = next - i;
            const tg_ui_item *it = &s->items[i];
            int h = dt_item_h(it);
            if (y + h > C_VIEW_TOP && y < content_bot) {
                pb r = { C_PAD_X, y, C_ITEM_W, h };
                if (it->kind == TG_ITEM_FILTER) {
                    dt_draw_strip(ui, it, k, r, sel - i, s->focus, i, C_VIEW_TOP, content_bot);
                } else {
                    dt_pane_row(ui, it, r, i == sel && s->focus == 1);
                    if (selectable(it)) dt_hit_row_clipped(ui, r.x, r.y, r.w, r.h, i, C_VIEW_TOP, content_bot);
                }
            }
            y += h + dt_item_gap(it);
            i = next;
        }
        ui->clip = saved_clip;
        ui_row_box(ui, sel);
    }

    dt_draw_scrollbar(ui, view_h, total_h);
    dt_draw_header(ui, s, at_root);
    if (bar_index >= 0) {
        pb br = { C_PAD_X, TG_UI_H - C_BAR_H - 2, C_ITEM_W, C_BAR_H };
        int sel = s->focus && !s->scroll ? s->sel : -1;
        dt_draw_bar(ui, &s->items[bar_index], br, sel == bar_index && s->focus == 1);
        ui_hit_add(ui, br.x, br.y, br.w, br.h, TG_UI_ITEM, bar_index);
    }
    ui->pane_ok = 0;
}

int tg_ui_dialog(tg_ui *ui, const char *title, const char *text, const char *ok, const char *alt, int danger) {
    int w = 228, h = 212, x = (TG_UI_W - w) / 2, y = (TG_UI_H - h) / 2;
    pb box = { x, y, w, h };
    uint32_t *base = malloc((size_t)w * (size_t)h * 4);
    if (!base) return -1;
    scrim(ui);
    for (int r = 0; r < h; r++)
        memcpy(base + (size_t)r * w, ui->px + (size_t)(y + r) * TG_UI_W + x, (size_t)w * 4);
    int focus = danger ? 1 : 0;
    int pointer = modal_begin(ui);
    for (;;) {
        restore(ui, base, box);
        ui->nhits = 0;
        ui_hit_add(ui, x, y, w, h, TG_UI_CARD, 0);
        tg_ui_rect(ui, x, y, w, h, 14, C_MODAL);
        if (danger) tg_ui_outline(ui, x, y, w, h, 14, 2, 0x99ff6b6bu);
        else edge(ui, x, y, w, h, 14, 2, C_CARD_EDGE, 0);

        text_fit(ui, TG_FONT_SMALL, x + 12, y + 14, title ? title : "", w - 24, C_TEXT);
        if (text && *text) {
            int start[6], len[6];
            int nl = wrap_all(ui, TG_FONT_SMALL, text, w - 24, start, len);
            if (nl > 3) nl = 3;
            int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
            for (int i = 0; i < nl; i++) {
                char buf[256];
                int k = len[i] < 255 ? len[i] : 255;
                memcpy(buf, text + start[i], (size_t)k);
                buf[k] = 0;
                tg_ui_text(ui, TG_FONT_SMALL, x + 12, y + 50 + i * sh, buf, C_MUTED);
            }
        }
        int bw = 100, bh = 50, by = y + h - 60;
        int bxx[2] = { x + 10, x + w - 10 - bw };
        const char *labels[2] = { ok ? ok : "OK", alt ? alt : "Cancel" };
        int lh = tg_ui_line_height(ui, TG_FONT_SMALL);
        for (int i = 0; i < 2; i++) {
            int sel = i == focus;
            uint32_t fill = i == 0 ? (danger ? C_DANGER : C_ACCENT) : 0;
            if (sel) tg_ui_rect(ui, bxx[i], by, bw, bh, 12, fill ? fill : C_ACCENT_DEEP);
            tg_ui_outline(ui, bxx[i], by, bw, bh, 12, 2,
                          i == 0 ? (danger ? C_DANGER : C_ACCENT) : C_MUTED);
            uint32_t ink = !sel ? (i == 0 ? (danger ? C_DANGER : C_ACCENT) : C_TEXT)
                                : fill ? (danger ? 0xffffffffu : C_ACCENT_INK) : C_ACCENT;
            dt_text_center(ui, TG_FONT_SMALL, bxx[i] + 3, bw - 6, by + (bh - lh) / 2, labels[i], ink);
            ui_hit_add(ui, bxx[i], by, bw, bh, TG_UI_ITEM, i);
        }
        ui_state_dialog(ui, title, text, ok, alt, danger, focus);
        tg_ui_present(ui);
        int k = modal_key(ui, &focus);
        if (k == TG_UI_LEFT) focus = 0;
        if (k == TG_UI_RIGHT) focus = 1;
        if (k == TG_UI_OK || k == TG_UI_BACK || k == TG_UI_EXIT) {
            free(base);
            ui_state_modal_end(ui);
            modal_end(ui, pointer);
            return k == TG_UI_EXIT ? -1 : k == TG_UI_OK && focus == 0;
        }
    }
}

int tg_ui_detail(tg_ui *ui, const char *title, const char *text, int level) {
    int w = 230, h = 230, x = (TG_UI_W - w) / 2, y = (TG_UI_H - h) / 2;
    int pad = 10, hdr = 42, top = y + hdr + 6, foot_h = 24;
    int lh = tg_ui_line_height(ui, TG_FONT_MONO);
    int vis = (y + h - foot_h - top) / lh;
    if (vis < 1) vis = 1;
    int start[DETAIL_LINES], len[DETAIL_LINES];
    int n = wrap_all(ui, TG_FONT_MONO, text ? text : "", w - 2 * pad, start, len);
#ifdef TG_HOST
    detail_text(title, text ? text : "", start, len, n);
#endif
    pb box = { x, y, w, h };
    uint32_t *base = malloc((size_t)w * (size_t)h * 4);
    if (!base) return -1;
    scrim(ui);
    for (int r = 0; r < h; r++)
        memcpy(base + (size_t)r * w, ui->px + (size_t)(y + r) * TG_UI_W + x, (size_t)w * 4);
    uint32_t tc = level == 2 ? C_DANGER : level == 1 ? TG_UI_DOT_AMBER : C_TEXT;
    int first = 0, pointer = modal_begin(ui), inside = 0;
    int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
    int tl = tg_ui_line_height(ui, TG_FONT_TITLE);
    for (;;) {
        restore(ui, base, box);
        ui->nhits = 0;
        ui_hit_add(ui, x, y, w, h, TG_UI_ITEM, 0);
        tg_ui_rect(ui, x, y, w, h, 12, level ? C_DIAGNOSTIC_BG : C_MODAL);
        tg_ui_outline(ui, x, y, w, h, 12, 2,
                      level == 2 ? 0x99ff6b6bu : level == 1 ? TG_UI_DOT_AMBER : C_CARD_EDGE);
        text_fit(ui, TG_FONT_STRONG, x + pad, y + (hdr - tg_ui_line_height(ui, TG_FONT_STRONG)) / 2,
                 title ? title : "", w - 2 * pad - 40, tc);
        tg_ui_rect(ui, x + w - 40, y + 3, 36, 36, 10, C_PANE_CHIP);
        dt_text_center(ui, TG_FONT_TITLE, x + w - 40, 36, y + 3 + (36 - tl) / 2 - 1, "×", C_MUTED);
        ui_hit_add(ui, x + w - 44, y, 44, hdr, TG_UI_NOWHERE, 0);
        tg_ui_rect(ui, x + pad, y + hdr, w - 2 * pad, 1, 0, C_LINE);
        for (int i = 0; i < vis && first + i < n; i++) {
            char buf[256];
            int k = len[first + i] < 255 ? len[first + i] : 255;
            memcpy(buf, text + start[first + i], (size_t)k);
            buf[k] = 0;
            tg_ui_text(ui, TG_FONT_MONO, x + pad, top + i * lh, buf, level ? C_DIAGNOSTIC_TEXT : C_LOG_TEXT);
        }
        char foot[48];
        if (n > vis) snprintf(foot, sizeof foot, "%d-%d of %d", first + 1, first + vis < n ? first + vis : n, n);
        else snprintf(foot, sizeof foot, "Tap to close");
        dt_text_center(ui, TG_FONT_SMALL, x + pad, w - 2 * pad, y + h - foot_h + (foot_h - sh) / 2, foot, C_MUTED);
        ui_state_detail(ui, title, text ? text : "", first, n);
        tg_ui_present(ui);
        int k = modal_key(ui, &inside);
        if (k == TG_UI_UP && first > 0) first--;
        if (k == TG_UI_DOWN && first + vis < n) first++;
        if (k == TG_UI_OK || k == TG_UI_BACK || k == TG_UI_LEFT || k == TG_UI_EXIT) {
            free(base);
            ui_state_modal_end(ui);
            modal_end(ui, pointer);
            return k == TG_UI_EXIT ? -1 : k == TG_UI_OK ? 1 : 0;
        }
    }
}

int tg_ui_dropdown(tg_ui *ui, const char *title, const char *const *options, int n, int current) {
    if (n <= 0) return -1;
    int vis = n > 3 ? 3 : n;
    int rowh = 48, hdr = 42;
    int w = 228, h = hdr + vis * rowh + 14;
    int x = (TG_UI_W - w) / 2, y = (TG_UI_H - h) / 2;
    pb box = { x, y, w, h };
    uint32_t *base = malloc((size_t)w * (size_t)h * 4);
    if (!base) return -1;
    scrim(ui);
    for (int r = 0; r < h; r++)
        memcpy(base + (size_t)r * w, ui->px + (size_t)(y + r) * TG_UI_W + x, (size_t)w * 4);
    int sel = current >= 0 && current < n ? current : 0, start = 0;
    int pointer = modal_begin(ui);
    int lh = tg_ui_line_height(ui, TG_FONT_STRONG);
    int sh = tg_ui_line_height(ui, TG_FONT_SMALL);
    int tl = tg_ui_line_height(ui, TG_FONT_TITLE);
    for (;;) {
        if (sel < start) start = sel;
        if (sel >= start + vis) start = sel - vis + 1;
        restore(ui, base, box);
        ui->nhits = 0;
        ui_hit_add(ui, x, y, w, h, TG_UI_CARD, 0);
        tg_ui_rect(ui, x, y, w, h, 14, C_MODAL);
        edge(ui, x, y, w, h, 14, 2, C_CARD_EDGE, 0);
        text_fit(ui, TG_FONT_SMALL, x + 12, y + (hdr - sh) / 2, title ? title : "", w - 58, C_ACCENT);
        tg_ui_rect(ui, x + w - 40, y + 3, 36, 36, 10, C_PANE_CHIP);
        dt_text_center(ui, TG_FONT_TITLE, x + w - 40, 36, y + 3 + (36 - tl) / 2 - 1, "×", C_MUTED);
        ui_hit_add(ui, x + w - 44, y, 44, hdr, TG_UI_NOWHERE, 0);
        for (int j = 0; j < vis && start + j < n; j++) {
            int i = start + j, oy = y + hdr + 6 + j * rowh;
            ui_hit_add(ui, x + 8, oy, w - 16, rowh - 4, TG_UI_ITEM, i);
            if (i == sel) {
                tg_ui_rect(ui, x + 8, oy, w - 16, rowh - 4, 10, C_PANE_SEL);
                tg_ui_outline(ui, x + 8, oy, w - 16, rowh - 4, 10, 2, C_ACCENT);
            }
            text_fit(ui, TG_FONT_STRONG, x + 16, oy + (rowh - 4 - lh) / 2, options[i], w - 48,
                     i == current ? C_ACCENT : C_TEXT);
            if (i == current) dt_dot(ui, x + w - 26, oy + (rowh - 4 - 10) / 2, 10, C_ACCENT);
        }
        ui_state_dropdown(ui, title, options, n, current, sel);
        tg_ui_present(ui);
        int k = modal_key(ui, &sel);
        if (k == TG_UI_UP && sel > 0) sel--;
        else if (k == TG_UI_DOWN && sel + 1 < n) sel++;
        else if (k == TG_UI_OK || k == TG_UI_RIGHT || k == TG_UI_BACK || k == TG_UI_LEFT || k == TG_UI_EXIT) {
            free(base);
            ui_state_modal_end(ui);
            modal_end(ui, pointer);
            return k == TG_UI_EXIT ? -2 : k == TG_UI_OK || k == TG_UI_RIGHT ? sel : -1;
        }
    }
}
