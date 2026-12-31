/*
 * DT501 (TG_UI_EW_WAYLAND) platform backend for tg_ui:
 * Weston + GBM RGB565 surface (240x240, rotated 180 deg), gui_hide lease,
 * and /dev/input/event0 touch (no EVIOCGRAB: core.display suppresses stock
 * touches while gui_hide is held).
 *
 * Loads libwayland-client.so and libgbm.so with dlopen so ELFs stay within
 * ALLOWED_NEEDED. Included from ui.c when TG_UI_EW_WAYLAND && !TG_HOST.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */

#define DT_SIDE TG_UI_W
#define DT_RGB565_FMT 0x36314752u
#define DT_GBM_USAGE 4u
#define DT_GBM_CPU_MAP 6
#define DT_GBM_CPU_UNMAP 7
#define DT_GBM_META_FD 36
#define DT_MAX_SLOTS 32
#define DT_DRAG_PX 8
#define DT_MODAL_STEP_PX 20
#define DT_SLIDER_STEP_PX 4

typedef uint32_t dt_u32;
typedef struct wl_proxy dt_proxy;
typedef struct wl_interface dt_iface;
typedef struct {
    const char *name, *signature;
    const dt_iface **types;
} dt_msg;
struct wl_interface {
    const char *name;
    int version, nreq;
    const dt_msg *req;
    int nev;
    const dt_msg *ev;
};
typedef void (*dt_fn)(void);
struct wl_array {
    size_t size, alloc;
    void *data;
};

static struct {
    int loaded;
    void *wl;
    void *gbm;
    dt_proxy *(*display_connect)(const char *);
    void (*display_disconnect)(dt_proxy *);
    int (*display_roundtrip)(dt_proxy *);
    int (*display_dispatch)(dt_proxy *);
    int (*display_dispatch_pending)(dt_proxy *);
    int (*display_flush)(dt_proxy *);
    int (*display_get_fd)(dt_proxy *);
    dt_proxy *(*proxy_marshal_flags)(dt_proxy *, dt_u32, const dt_iface *, dt_u32, dt_u32, ...);
    int (*proxy_add_listener)(dt_proxy *, dt_fn *, void *);
    void (*proxy_destroy)(dt_proxy *);
    dt_u32 (*proxy_get_version)(dt_proxy *);
    const dt_iface *reg_i, *comp_i, *surf_i, *buf_i, *out_i, *region_i, *cb_i;

    void *(*gbm_create_device)(int);
    void (*gbm_device_destroy)(void *);
    void *(*gbm_bo_create)(void *, dt_u32, dt_u32, dt_u32, dt_u32);
    void (*gbm_bo_destroy)(void *);
    dt_u32 (*gbm_bo_get_stride)(void *);
    dt_u32 (*gbm_bo_get_format)(void *);
    int (*gbm_bo_get_fd)(void *);
    int (*gbm_perform)(int, ...);
} DT;

static dt_iface dt_wm_i, dt_xs_i, dt_top_i, dt_pres_i, dt_fb_i, dt_backend_i, dt_params_i;
static const dt_iface *dt_xs_args[2], *dt_top_args[1], *dt_out_arg[1], *dt_fb_args[2];
static const dt_iface *dt_new_params[1], *dt_new_buf[1], *dt_scalar[7];
static dt_msg dt_wm_req[4], dt_wm_ev[1], dt_xs_req[5], dt_xs_ev[1], dt_top_req[12], dt_top_ev[2];
static dt_msg dt_pres_req[2], dt_pres_ev[1], dt_fb_ev[3], dt_backend_req[2], dt_params_req[4], dt_params_ev[2];

static void dt_init_ifaces(void) {
    dt_xs_args[0] = &dt_xs_i; dt_xs_args[1] = DT.surf_i;
    dt_top_args[0] = &dt_top_i;
    dt_out_arg[0] = DT.out_i;
    dt_fb_args[0] = DT.surf_i; dt_fb_args[1] = &dt_fb_i;
    dt_new_params[0] = &dt_params_i;
    dt_new_buf[0] = DT.buf_i;

    dt_wm_req[0] = (dt_msg){ "destroy", "", NULL };
    dt_wm_req[2] = (dt_msg){ "get_xdg_surface", "no", dt_xs_args };
    dt_wm_req[3] = (dt_msg){ "pong", "u", dt_scalar };
    dt_wm_ev[0] = (dt_msg){ "ping", "u", dt_scalar };
    dt_wm_i = (dt_iface){ "xdg_wm_base", 1, 4, dt_wm_req, 1, dt_wm_ev };

    dt_xs_req[0] = (dt_msg){ "destroy", "", NULL };
    dt_xs_req[1] = (dt_msg){ "get_toplevel", "n", dt_top_args };
    dt_xs_req[3] = (dt_msg){ "set_window_geometry", "iiii", dt_scalar };
    dt_xs_req[4] = (dt_msg){ "ack_configure", "u", dt_scalar };
    dt_xs_ev[0] = (dt_msg){ "configure", "u", dt_scalar };
    dt_xs_i = (dt_iface){ "xdg_surface", 1, 5, dt_xs_req, 1, dt_xs_ev };

    dt_top_req[0] = (dt_msg){ "destroy", "", NULL };
    dt_top_req[2] = (dt_msg){ "set_title", "s", dt_scalar };
    dt_top_req[3] = (dt_msg){ "set_app_id", "s", dt_scalar };
    dt_top_req[11] = (dt_msg){ "set_fullscreen", "?o", dt_out_arg };
    dt_top_ev[0] = (dt_msg){ "configure", "iia", dt_scalar };
    dt_top_ev[1] = (dt_msg){ "close", "", NULL };
    dt_top_i = (dt_iface){ "xdg_toplevel", 1, 12, dt_top_req, 2, dt_top_ev };

    dt_pres_req[0] = (dt_msg){ "destroy", "", NULL };
    dt_pres_req[1] = (dt_msg){ "feedback", "on", dt_fb_args };
    dt_pres_ev[0] = (dt_msg){ "clock_id", "u", dt_scalar };
    dt_pres_i = (dt_iface){ "wp_presentation", 1, 2, dt_pres_req, 1, dt_pres_ev };

    dt_fb_ev[0] = (dt_msg){ "sync_output", "o", dt_out_arg };
    dt_fb_ev[1] = (dt_msg){ "presented", "uuuuuuu", dt_scalar };
    dt_fb_ev[2] = (dt_msg){ "discarded", "", NULL };
    dt_fb_i = (dt_iface){ "wp_presentation_feedback", 1, 0, NULL, 3, dt_fb_ev };

    dt_backend_req[0] = (dt_msg){ "destroy", "", NULL };
    dt_backend_req[1] = (dt_msg){ "create_params", "n", dt_new_params };
    dt_backend_i = (dt_iface){ "gbm_buffer_backend", 1, 2, dt_backend_req, 0, NULL };

    dt_params_req[0] = (dt_msg){ "destroy", "", NULL };
    dt_params_req[1] = (dt_msg){ "create", "hhuuui", dt_scalar };
    dt_params_req[2] = (dt_msg){ "add_modifier", "huuu", dt_scalar };
    dt_params_req[3] = (dt_msg){ "create_modifier", "uuuhuui", dt_scalar };
    dt_params_ev[0] = (dt_msg){ "created", "n", dt_new_buf };
    dt_params_ev[1] = (dt_msg){ "failed", "", NULL };
    dt_params_i = (dt_iface){ "gbm_buffer_params", 1, 4, dt_params_req, 2, dt_params_ev };
}

#define dt_load_sym(ui, h, dst, name) do { \
    *(void **)&(dst) = dlsym((h), (name)); \
    if (!(dst)) { ui_log((ui), 'E', "missing symbol %s: %s", (name), dlerror()); return -1; } \
} while (0)

static int dt_load_libs(tg_ui *ui) {
    if (DT.loaded) return DT.loaded > 0 ? 0 : -1;
    DT.loaded = -1;
    DT.wl = dlopen("/system/lib64/libwayland-client.so", RTLD_NOW | RTLD_LOCAL);
    if (!DT.wl) { ui_log(ui, 'E', "dlopen libwayland-client.so: %s", dlerror()); return -1; }
    DT.gbm = dlopen("/system/lib64/libgbm.so", RTLD_NOW | RTLD_LOCAL);
    if (!DT.gbm) { ui_log(ui, 'E', "dlopen libgbm.so: %s", dlerror()); return -1; }

    dt_load_sym(ui, DT.wl, DT.display_connect, "wl_display_connect");
    dt_load_sym(ui, DT.wl, DT.display_disconnect, "wl_display_disconnect");
    dt_load_sym(ui, DT.wl, DT.display_roundtrip, "wl_display_roundtrip");
    dt_load_sym(ui, DT.wl, DT.display_dispatch, "wl_display_dispatch");
    dt_load_sym(ui, DT.wl, DT.display_dispatch_pending, "wl_display_dispatch_pending");
    dt_load_sym(ui, DT.wl, DT.display_flush, "wl_display_flush");
    dt_load_sym(ui, DT.wl, DT.display_get_fd, "wl_display_get_fd");
    dt_load_sym(ui, DT.wl, DT.proxy_marshal_flags, "wl_proxy_marshal_flags");
    dt_load_sym(ui, DT.wl, DT.proxy_add_listener, "wl_proxy_add_listener");
    dt_load_sym(ui, DT.wl, DT.proxy_destroy, "wl_proxy_destroy");
    dt_load_sym(ui, DT.wl, DT.proxy_get_version, "wl_proxy_get_version");
    dt_load_sym(ui, DT.wl, DT.reg_i, "wl_registry_interface");
    dt_load_sym(ui, DT.wl, DT.comp_i, "wl_compositor_interface");
    dt_load_sym(ui, DT.wl, DT.surf_i, "wl_surface_interface");
    dt_load_sym(ui, DT.wl, DT.buf_i, "wl_buffer_interface");
    dt_load_sym(ui, DT.wl, DT.out_i, "wl_output_interface");
    dt_load_sym(ui, DT.wl, DT.region_i, "wl_region_interface");
    dt_load_sym(ui, DT.wl, DT.cb_i, "wl_callback_interface");

    dt_load_sym(ui, DT.gbm, DT.gbm_create_device, "gbm_create_device");
    dt_load_sym(ui, DT.gbm, DT.gbm_device_destroy, "gbm_device_destroy");
    dt_load_sym(ui, DT.gbm, DT.gbm_bo_create, "gbm_bo_create");
    dt_load_sym(ui, DT.gbm, DT.gbm_bo_destroy, "gbm_bo_destroy");
    dt_load_sym(ui, DT.gbm, DT.gbm_bo_get_stride, "gbm_bo_get_stride");
    dt_load_sym(ui, DT.gbm, DT.gbm_bo_get_format, "gbm_bo_get_format");
    dt_load_sym(ui, DT.gbm, DT.gbm_bo_get_fd, "gbm_bo_get_fd");
    dt_load_sym(ui, DT.gbm, DT.gbm_perform, "gbm_perform");

    dt_init_ifaces();
    DT.loaded = 1;
    return 0;
}

#define dt_send(p, op, ...) DT.proxy_marshal_flags((p), (op), NULL, 1, 0, __VA_ARGS__)

typedef struct {
    dt_proxy *p;
    dt_u32 id;
    char label[80];
    int width, height, removed;
} dt_output;

typedef struct {
    tg_ui *ui;
    dt_proxy *display, *comp, *backend, *wm, *pres, *surface;
    dt_proxy *images[2], *imported;
    void *bos[2], *gbm_dev;
    int card, busy[2], next_buf, frame_pending;
    int w, h, fullscreen, ready, closed;
    dt_output outputs[16], *target;
    int noutputs;

    int touch_fd;
    struct input_absinfo ax, ay, slots;
    int slot, contacts, tracking, held, dragging, slider_hit, cancelled, moved;
    int down_x, down_y, last_x, last_y, drag_last_y, drag_accum, slider_last_x;
    struct { int down, x, y; } pt[DT_MAX_SLOTS];
    struct input_event ev_buf[64];
    size_t ev_pos, ev_len;
} dt501_ctx;

/* ---- Wayland listeners ---------------------------------------------------- */

static void dt_wm_ping(void *d, dt_proxy *p, dt_u32 serial) { (void)d; dt_send(p, 3, serial); }
static dt_fn dt_wm_cb[] = { (dt_fn)dt_wm_ping };

static void dt_out_geom(void *d, dt_proxy *p, int x, int y, int w, int h, int s, const char *m, const char *n, int t) {
    (void)d; (void)p; (void)x; (void)y; (void)w; (void)h; (void)s; (void)m; (void)n; (void)t;
}
static void dt_out_mode(void *d, dt_proxy *p, dt_u32 flags, int x, int y, int rate) {
    (void)p; (void)rate;
    dt_output *o = d;
    if (flags & 1) { o->width = x; o->height = y; }
}
static void dt_out_done(void *d, dt_proxy *p) { (void)d; (void)p; }
static void dt_out_scale(void *d, dt_proxy *p, int s) { (void)d; (void)p; (void)s; }
static void dt_out_name(void *d, dt_proxy *p, const char *s) {
    (void)p;
    dt_output *o = d;
    snprintf(o->label, sizeof o->label, "%s", s);
}
static void dt_out_desc(void *d, dt_proxy *p, const char *s) { (void)d; (void)p; (void)s; }
static dt_fn dt_out_cb[] = { (dt_fn)dt_out_geom, (dt_fn)dt_out_mode, (dt_fn)dt_out_done,
                              (dt_fn)dt_out_scale, (dt_fn)dt_out_name, (dt_fn)dt_out_desc };

static void dt_surf_enter(void *d, dt_proxy *p, dt_proxy *out) { (void)d; (void)p; (void)out; }
static void dt_surf_leave(void *d, dt_proxy *p, dt_proxy *out) {
    (void)p;
    dt501_ctx *c = d;
    if (c->target && out == c->target->p) c->closed = 1;
}
static dt_fn dt_surf_cb[] = { (dt_fn)dt_surf_enter, (dt_fn)dt_surf_leave };

static void dt_frame_done(void *d, dt_proxy *p, dt_u32 time) {
    (void)time;
    dt501_ctx *c = d;
    c->frame_pending = 0;
    DT.proxy_destroy(p);
}
static dt_fn dt_frame_cb[] = { (dt_fn)dt_frame_done };

static void dt_buf_release(void *d, dt_proxy *p) {
    dt501_ctx *c = d;
    for (int i = 0; i < 2; i++)
        if (c->images[i] == p) c->busy[i] = 0;
}
static dt_fn dt_release_cb[] = { (dt_fn)dt_buf_release };

static void dt_pres_clock(void *d, dt_proxy *p, dt_u32 id) { (void)d; (void)p; (void)id; }
static dt_fn dt_clock_cb[] = { (dt_fn)dt_pres_clock };
static void dt_fb_sync(void *d, dt_proxy *p, dt_proxy *out) { (void)d; (void)p; (void)out; }
static void dt_fb_presented(void *d, dt_proxy *p, dt_u32 a, dt_u32 b, dt_u32 c, dt_u32 e, dt_u32 f, dt_u32 g, dt_u32 h) {
    (void)d; (void)a; (void)b; (void)c; (void)e; (void)f; (void)g; (void)h;
    DT.proxy_destroy(p);
}
static void dt_fb_discarded(void *d, dt_proxy *p) { (void)d; DT.proxy_destroy(p); }
static dt_fn dt_fb_cb[] = { (dt_fn)dt_fb_sync, (dt_fn)dt_fb_presented, (dt_fn)dt_fb_discarded };

static void dt_params_created(void *d, dt_proxy *p, dt_proxy *b) { (void)p; ((dt501_ctx *)d)->imported = b; }
static void dt_params_failed(void *d, dt_proxy *p) { (void)p; ui_log(((dt501_ctx *)d)->ui, 'E', "GBM import failed"); }
static dt_fn dt_params_cb[] = { (dt_fn)dt_params_created, (dt_fn)dt_params_failed };

static void dt_reg_added(void *d, dt_proxy *r, dt_u32 id, const char *name, dt_u32 ver) {
    dt501_ctx *c = d;
    if (!strcmp(name, "wp_presentation") && !c->pres) {
        c->pres = DT.proxy_marshal_flags(r, 0, &dt_pres_i, 1, 0, id, name, 1u, NULL);
        if (c->pres) DT.proxy_add_listener(c->pres, dt_clock_cb, c);
        return;
    }
    if (!strcmp(name, "wl_output") && ver >= 4 && c->noutputs < 16) {
        dt_output *o = &c->outputs[c->noutputs++];
        o->id = id;
        o->p = DT.proxy_marshal_flags(r, 0, DT.out_i, 4, 0, id, name, 4u, NULL);
        if (o->p) DT.proxy_add_listener(o->p, dt_out_cb, o);
        return;
    }
    if (!c->comp && !strcmp(name, "wl_compositor"))
        c->comp = DT.proxy_marshal_flags(r, 0, DT.comp_i, 1, 0, id, name, 1u, NULL);
    else if (!c->backend && !strcmp(name, "gbm_buffer_backend"))
        c->backend = DT.proxy_marshal_flags(r, 0, &dt_backend_i, 1, 0, id, name, 1u, NULL);
    else if (!c->wm && !strcmp(name, "xdg_wm_base")) {
        c->wm = DT.proxy_marshal_flags(r, 0, &dt_wm_i, 1, 0, id, name, 1u, NULL);
        if (c->wm) DT.proxy_add_listener(c->wm, dt_wm_cb, c);
    }
}
static void dt_reg_removed(void *d, dt_proxy *p, dt_u32 id) {
    (void)p;
    dt501_ctx *c = d;
    for (int i = 0; i < c->noutputs; i++) {
        if (c->outputs[i].id == id) {
            c->outputs[i].removed = 1;
            if (c->target == &c->outputs[i]) c->closed = 1;
        }
    }
}
static dt_fn dt_reg_cb[] = { (dt_fn)dt_reg_added, (dt_fn)dt_reg_removed };

static void dt_xs_cfg(void *d, dt_proxy *p, dt_u32 serial) {
    dt501_ctx *c = d;
    dt_send(p, 4, serial);
    if (c->w != DT_SIDE || c->h != DT_SIDE || !c->fullscreen) { c->closed = 1; return; }
    dt_send(p, 3, 0, 0, c->w, c->h);
    c->ready = 1;
}
static void dt_top_cfg(void *d, dt_proxy *p, int32_t width, int32_t height, struct wl_array *states) {
    (void)p;
    dt501_ctx *c = d;
    c->fullscreen = 0;
    for (size_t i = 0; i < states->size / sizeof(dt_u32); i++)
        if (((dt_u32 *)states->data)[i] == 2) c->fullscreen = 1;
    c->w = width ? width : DT_SIDE;
    c->h = height ? height : DT_SIDE;
}
static void dt_top_close(void *d, dt_proxy *p) { (void)p; ((dt501_ctx *)d)->closed = 1; }
static dt_fn dt_xs_cb[] = { (dt_fn)dt_xs_cfg };
static dt_fn dt_top_cb[] = { (dt_fn)dt_top_cfg, (dt_fn)dt_top_close };

/* ---- Display & GBM -------------------------------------------------------- */

static int dt_prepare_buffer(dt501_ctx *c, int idx) {
    c->imported = NULL;
    void *bo = DT.gbm_bo_create(c->gbm_dev, DT_SIDE, DT_SIDE, DT_RGB565_FMT, DT_GBM_USAGE);
    if (!bo) { ui_log(c->ui, 'E', "gbm_bo_create failed"); return -1; }
    dt_u32 pitch = DT.gbm_bo_get_stride(bo), actual = DT.gbm_bo_get_format(bo);
    if (actual != DT_RGB565_FMT || pitch < DT_SIDE * 2u || pitch > 16384u) {
        DT.gbm_bo_destroy(bo);
        return -1;
    }
    int fd = DT.gbm_bo_get_fd(bo), meta = -1;
    if (fd < 0 || DT.gbm_perform(DT_GBM_META_FD, bo, &meta) || meta < 0) {
        DT.gbm_bo_destroy(bo);
        return -1;
    }
    dt_proxy *params = DT.proxy_marshal_flags(c->backend, 1, &dt_params_i, 1, 0, NULL);
    if (!params) { DT.gbm_bo_destroy(bo); return -1; }
    DT.proxy_add_listener(params, dt_params_cb, c);
    dt_send(params, 1, fd, meta, (dt_u32)DT_SIDE, (dt_u32)DT_SIDE, DT_RGB565_FMT, DT_GBM_USAGE);
    if (DT.display_roundtrip(c->display) < 0 || !c->imported) {
        DT.proxy_marshal_flags(params, 0, NULL, 1, 1);
        DT.gbm_bo_destroy(bo);
        return -1;
    }
    DT.proxy_marshal_flags(params, 0, NULL, 1, 1);
    c->images[idx] = c->imported;
    c->bos[idx] = bo;
    DT.proxy_add_listener(c->imported, dt_release_cb, c);
    return 0;
}

static void screen_close(tg_ui *ui) {
    dt501_ctx *c = ui->wl_ctx;
    if (!c) return;
    if (c->touch_fd >= 0) close(c->touch_fd);
    if (c->display) DT.display_disconnect(c->display);
    for (int i = 0; i < 2; i++) if (c->bos[i]) DT.gbm_bo_destroy(c->bos[i]);
    if (c->gbm_dev) DT.gbm_device_destroy(c->gbm_dev);
    if (c->card >= 0) close(c->card);
    free(c);
    ui->wl_ctx = NULL;
}

static int screen_open(tg_ui *ui) {
    if (dt_load_libs(ui) < 0) return -1;
    dt501_ctx *c = calloc(1, sizeof *c);
    if (!c) return -1;
    c->ui = ui;
    c->card = c->touch_fd = -1;
    c->w = c->h = DT_SIDE;
    ui->wl_ctx = c;

    setenv("XDG_RUNTIME_DIR", TG_PATH_RAM_TMP, 0);
    c->display = DT.display_connect(NULL);
    if (!c->display) { ui_log(ui, 'E', "wl_display_connect failed"); goto fail; }
    dt_proxy *reg = DT.proxy_marshal_flags(c->display, 1, DT.reg_i, DT.proxy_get_version(c->display), 0, NULL);
    DT.proxy_add_listener(reg, dt_reg_cb, c);
    if (DT.display_roundtrip(c->display) < 0 || !c->comp || !c->wm || !c->backend) {
        ui_log(ui, 'E', "missing Wayland globals");
        goto fail;
    }
    DT.display_roundtrip(c->display);
    for (int i = 0; i < c->noutputs; i++)
        if (!c->outputs[i].removed && !strcmp(c->outputs[i].label, "MAIN")) c->target = &c->outputs[i];
    if (!c->target || c->target->width != DT_SIDE || c->target->height != DT_SIDE) {
        ui_log(ui, 'E', "MAIN %dx%d output not found", DT_SIDE, DT_SIDE);
        goto fail;
    }

    c->card = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (c->card < 0) { ui_log(ui, 'E', "open /dev/dri/card0: %s", strerror(errno)); goto fail; }
    c->gbm_dev = DT.gbm_create_device(c->card);
    if (!c->gbm_dev || dt_prepare_buffer(c, 0) < 0 || dt_prepare_buffer(c, 1) < 0) {
        ui_log(ui, 'E', "GBM buffer setup failed");
        goto fail;
    }

    c->surface = DT.proxy_marshal_flags(c->comp, 0, DT.surf_i, 1, 0, NULL);
    DT.proxy_add_listener(c->surface, dt_surf_cb, c);
    dt_proxy *region = DT.proxy_marshal_flags(c->comp, 1, DT.region_i, 1, 0, NULL);
    dt_send(region, 1, 0, 0, DT_SIDE, DT_SIDE);
    dt_send(c->surface, 4, region);
    DT.proxy_marshal_flags(region, 0, NULL, 1, 1);

    dt_proxy *xs = DT.proxy_marshal_flags(c->wm, 2, &dt_xs_i, 1, 0, NULL, c->surface);
    DT.proxy_add_listener(xs, dt_xs_cb, c);
    dt_proxy *top = DT.proxy_marshal_flags(xs, 1, &dt_top_i, 1, 0, NULL);
    DT.proxy_add_listener(top, dt_top_cb, c);
    dt_send(top, 2, "Tinkerglass");
    dt_send(top, 3, "org.tinkerglass.settings");
    dt_send(top, 11, c->target->p);
    DT.proxy_marshal_flags(c->surface, 6, NULL, 1, 0);
    DT.display_flush(c->display);

    /* Wait for xdg_surface.configure before the first frame commit */
    int64_t deadline = tgc_mono_ms() + 2000;
    while (!c->ready && !c->closed && tgc_mono_ms() < deadline) {
        struct pollfd pfd = { .fd = DT.display_get_fd(c->display), .events = POLLIN };
        if (DT.display_flush(c->display) < 0 && errno == EAGAIN) pfd.events |= POLLOUT;
        int r = poll(&pfd, 1, 50);
        if (r > 0 && (pfd.revents & (POLLIN | POLLERR | POLLHUP)))
            if (DT.display_dispatch(c->display) < 0) break;
    }
    if (!c->ready || c->closed) { ui_log(ui, 'E', "Wayland surface not configured"); goto fail; }
    return 0;

fail:
    screen_close(ui);
    return -1;
}

static void dt_blit_rgb565_r180(const uint32_t *px, unsigned char *base, dt_u32 stride) {
    for (int y = 0; y < DT_SIDE; y++) {
        int dy = DT_SIDE - 1 - y;
        uint16_t *dst = (uint16_t *)(base + (size_t)dy * stride);
        const uint32_t *src = px + (size_t)y * DT_SIDE;
        for (int x = 0; x < DT_SIDE; x++) {
            uint32_t rgb = src[x];
            uint16_t p = (uint16_t)(((rgb >> 8) & 0xf800u) | ((rgb >> 5) & 0x7e0u) | ((rgb >> 3) & 31u));
            dst[DT_SIDE - 1 - x] = (uint16_t)((p << 8) | (p >> 8));
        }
    }
}

int tg_ui_present(tg_ui *ui) {
    if (ui->canvas) return -1;
    ui_state_flush(ui);
    dt501_ctx *c = ui->wl_ctx;
    if (!c || !c->ready || c->closed) return -1;

    if (DT.display_dispatch_pending(c->display) < 0) { c->closed = 1; return -1; }
    int64_t deadline = tgc_mono_ms() + 100;
    while ((c->frame_pending || c->busy[c->next_buf]) && !c->closed && tgc_mono_ms() < deadline) {
        if (DT.display_dispatch_pending(c->display) < 0) { c->closed = 1; return -1; }
        if (!c->frame_pending && !c->busy[c->next_buf]) break;
        struct pollfd pfd = { .fd = DT.display_get_fd(c->display), .events = POLLIN };
        if (DT.display_flush(c->display) < 0 && errno == EAGAIN) pfd.events |= POLLOUT;
        if (poll(&pfd, 1, 10) > 0 && (pfd.revents & (POLLIN | POLLERR | POLLHUP)))
            if (DT.display_dispatch(c->display) < 0) { c->closed = 1; return -1; }
    }
    if (c->busy[c->next_buf] || c->closed) return 0;

    int idx = c->next_buf;
    void *base = NULL;
    if (DT.gbm_perform(DT_GBM_CPU_MAP, c->bos[idx], &base) || !base || base == (void *)-1) return -1;
    dt_blit_rgb565_r180(ui->px, base, DT.gbm_bo_get_stride(c->bos[idx]));
    DT.gbm_perform(DT_GBM_CPU_UNMAP, c->bos[idx]);

    dt_proxy *cb = DT.proxy_marshal_flags(c->surface, 3, DT.cb_i, 1, 0, NULL);
    if (cb) { DT.proxy_add_listener(cb, dt_frame_cb, c); c->frame_pending = 1; }
    if (c->pres) {
        dt_proxy *fb = DT.proxy_marshal_flags(c->pres, 1, &dt_fb_i, 1, 0, c->surface, NULL);
        if (fb) DT.proxy_add_listener(fb, dt_fb_cb, c);
    }
    c->busy[idx] = 1;
    c->next_buf ^= 1;
    dt_send(c->surface, 1, c->images[idx], 0, 0);
    dt_send(c->surface, 2, 0, 0, c->w, c->h);
    DT.proxy_marshal_flags(c->surface, 6, NULL, 1, 0);
    DT.display_flush(c->display);
    if (!ui->pushed++) ui_log(ui, 'I', "first Wayland frame");
    return 0;
}

/* ---- GUI-hide lease (core.display) ---------------------------------------- */

static int lease_take(tg_ui *ui) {
    char p[TGC_PATH_MAX], ack[TGC_PATH_MAX];
    tgc_join(p, sizeof p, TG_PATH_RUN, TG_FILE_GUI_HIDE);
    tgc_join(ack, sizeof ack, TG_PATH_RUN, TG_FILE_GUI_HIDDEN);
    int fd = lock_file(p);
    if (fd < 0) {
        ui_log(ui, 'E', "GUI-hide lease unavailable (another app in front?)");
        return -1;
    }
    char b[32];
    int n = snprintf(b, sizeof b, "%d alpha=0\n", (int)getpid());
    if (ftruncate(fd, 0) == 0) (void)!pwrite(fd, b, (size_t)n, 0);
    for (int i = 0; i < 100; i++) {
        if (access(ack, F_OK) == 0) { ui->lease_fd = fd; return 0; }
        usleep(20000);
    }
    ui_log(ui, 'E', "the GUI did not hide (is a session with core.display running?)");
    unlink(p);
    close(fd);
    return -1;
}

static void lease_give(tg_ui *ui) {
    if (ui->lease_fd < 0) return;
    char p[TGC_PATH_MAX], ack[TGC_PATH_MAX];
    tgc_join(p, sizeof p, TG_PATH_RUN, TG_FILE_GUI_HIDE);
    tgc_join(ack, sizeof ack, TG_PATH_RUN, TG_FILE_GUI_HIDDEN);
    unlink(p);
    close(ui->lease_fd);
    ui->lease_fd = -1;
    for (int i = 0; i < 25 && access(ack, F_OK) == 0; i++) usleep(20000);
}

/* ---- Touch input ---------------------------------------------------------- */

void tg_ui_motion(tg_ui *ui, int on) { (void)ui; (void)on; }
void ui_touch_cancel(tg_ui *ui) {
    dt501_ctx *c = ui->wl_ctx;
    if (!c) return;
    if (c->contacts > 0) c->cancelled = 1;
    c->held = c->dragging = c->slider_hit = c->moved = c->drag_accum = 0;
}

static int dt_just_opened(tg_ui *ui) {
    if (tgc_mono_ms() - ui->opened_ms >= 250) return 0;
    ui->st_dropped++;
    ui_state_flush(ui);
    return 1;
}

static int keys_open(tg_ui *ui) {
    dt501_ctx *c = ui->wl_ctx;
    if (!c) return -1;
    int fd = open("/dev/input/event0", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) { ui_log(ui, 'W', "open /dev/input/event0: %s", strerror(errno)); return 0; }
    char name[128] = "";
    if (ioctl(fd, EVIOCGNAME(sizeof name - 1), name) < 0 || strcmp(name, "touch_chsc6410c")) {
        ui_log(ui, 'W', "unexpected input device: %s", name);
        close(fd);
        return 0;
    }
    if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &c->ax) < 0 ||
        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &c->ay) < 0 ||
        ioctl(fd, EVIOCGABS(ABS_MT_SLOT), &c->slots) < 0 ||
        c->slots.minimum != 0 || c->slots.maximum < 0 || c->slots.maximum >= DT_MAX_SLOTS ||
        c->ax.maximum <= c->ax.minimum || c->ay.maximum <= c->ay.minimum) {
        close(fd);
        return 0;
    }
    c->slot = c->slots.value;
    if (c->slot >= 0 && c->slot < DT_MAX_SLOTS) {
        c->pt[c->slot].x = c->ax.value;
        c->pt[c->slot].y = c->ay.value;
    }
    c->touch_fd = fd;
    return 0;
}

static void keys_close(tg_ui *ui) {
    dt501_ctx *c = ui->wl_ctx;
    if (!c || c->touch_fd < 0) return;
    close(c->touch_fd);
    c->touch_fd = -1;
}

static int dt_scale_px(int v, struct input_absinfo a) {
    if (v <= a.minimum) return 0;
    if (v >= a.maximum) return DT_SIDE - 1;
    int64_t range = (int64_t)a.maximum - a.minimum;
    return (int)((((int64_t)v - a.minimum) * (DT_SIDE - 1) + range / 2) / range);
}

static int dt_touch_event(tg_ui *ui, dt501_ctx *c, struct input_event e) {
    if (e.type == EV_SYN) {
#ifdef SYN_DROPPED
        if (e.code == SYN_DROPPED) {
            memset(c->pt, 0, sizeof c->pt);
            c->contacts = c->held = c->dragging = c->slider_hit = c->moved = c->cancelled = c->drag_accum = 0;
            return TG_UI_NONE;
        }
#endif
        if (e.code != SYN_REPORT) return TG_UI_NONE;
        if (!c->contacts) {
            int k = TG_UI_NONE;
            if (c->held && !c->dragging && !c->slider_hit && !c->moved && !c->cancelled && !dt_just_opened(ui))
                k = pointer_event(ui, c->last_x, c->last_y, 1);
            c->held = c->dragging = c->slider_hit = c->moved = c->cancelled = c->drag_accum = 0;
            return k;
        }
        if (c->cancelled) return TG_UI_NONE;
        if (c->contacts != 1 || !c->pt[c->tracking].down) {
            c->cancelled = 1;
            c->held = c->dragging = c->slider_hit = c->moved = c->drag_accum = 0;
            return TG_UI_NONE;
        }
        int u = dt_scale_px(c->pt[c->tracking].x, c->ax);
        int v = dt_scale_px(c->pt[c->tracking].y, c->ay);
        int x = DT_SIDE - 1 - u;
        int y = DT_SIDE - 1 - v;
        if (!c->held) {
            c->held = 1;
            c->dragging = 0;
            c->moved = 0;
            c->drag_accum = 0;
            c->down_x = c->last_x = x;
            c->down_y = c->last_y = c->drag_last_y = y;
            c->slider_last_x = x;
            tg_ui_target t = ui_hit_at(ui, x, y);
            c->slider_hit = t.zone == TG_UI_ITEM && t.part == TG_UI_TRACK;
            if (c->slider_hit && !dt_just_opened(ui)) return pointer_event(ui, x, y, 1);
            return TG_UI_NONE;
        }
        c->last_x = x;
        c->last_y = y;
        if (c->slider_hit) {
            if (abs(x - c->slider_last_x) >= DT_SLIDER_STEP_PX && !dt_just_opened(ui)) {
                c->slider_last_x = x;
                return pointer_event(ui, x, y, 1);
            }
            return TG_UI_NONE;
        }
        if (!c->dragging) {
            if (abs(y - c->down_y) >= DT_DRAG_PX) {
                c->dragging = 1;
                c->drag_last_y = c->down_y + (y > c->down_y ? DT_DRAG_PX : -DT_DRAG_PX);
            } else {
                if (abs(x - c->down_x) >= DT_DRAG_PX * 2) c->moved = 1;
                return TG_UI_NONE;
            }
        }
        if (c->dragging) {
            int dy = y - c->drag_last_y;
            c->drag_last_y = y;
            if (!ui->in_modal) {
                int prev = ui->scroll_px;
                ui->scroll_px -= dy;
                if (ui->scroll_px < 0) ui->scroll_px = 0;
                if (ui->scroll_px > ui->scroll_max) ui->scroll_px = ui->scroll_max;
                if (ui->scroll_px != prev) {
                    ui->hit = (tg_ui_target){ TG_UI_CARD, 0, 0, 0 };
                    return TG_UI_POINT;
                }
            } else {
                c->drag_accum += dy;
                if (c->drag_accum <= -DT_MODAL_STEP_PX) { c->drag_accum += DT_MODAL_STEP_PX; return TG_UI_DOWN; }
                if (c->drag_accum >= DT_MODAL_STEP_PX) { c->drag_accum -= DT_MODAL_STEP_PX; return TG_UI_UP; }
            }
        }
        return TG_UI_NONE;
    }
    if (e.type != EV_ABS) return TG_UI_NONE;
    if (e.code == ABS_MT_SLOT) c->slot = e.value;
    if (c->slot < 0 || c->slot > c->slots.maximum) return TG_UI_NONE;
    if (e.code == ABS_MT_POSITION_X) c->pt[c->slot].x = e.value;
    if (e.code == ABS_MT_POSITION_Y) c->pt[c->slot].y = e.value;
    if (e.code == ABS_MT_TRACKING_ID) {
        if (e.value < 0) {
            if (c->pt[c->slot].down) { c->pt[c->slot].down = 0; c->contacts--; }
        } else {
            if (!c->pt[c->slot].down) { c->pt[c->slot].down = 1; c->contacts++; }
            if (c->contacts == 1) c->tracking = c->slot;
        }
    }
    return TG_UI_NONE;
}

static int dt_drain_touch(tg_ui *ui, dt501_ctx *c) {
    int scrolled = 0;
    for (;;) {
        if (c->ev_pos >= c->ev_len) {
            if (c->touch_fd < 0) break;
            ssize_t b = read(c->touch_fd, c->ev_buf, sizeof c->ev_buf);
            if (b < 0) {
                if (errno == EINTR) continue;
                break;
            }
            if (b == 0 || (size_t)b % sizeof c->ev_buf[0] != 0) break;
            c->ev_pos = 0;
            c->ev_len = (size_t)b / sizeof c->ev_buf[0];
        }
        int k = dt_touch_event(ui, c, c->ev_buf[c->ev_pos++]);
        if (k == TG_UI_POINT) scrolled = 1;
        else if (k != TG_UI_NONE) return k;
    }
    return scrolled ? TG_UI_POINT : TG_UI_NONE;
}

static int key_next(tg_ui *ui, int timeout_ms) {
    dt501_ctx *c = ui->wl_ctx;
    if (!c) return TG_UI_EXIT;
    int64_t end = timeout_ms < 0 ? -1 : tgc_mono_ms() + timeout_ms;
    while (!g_stop && !c->closed) {
        if (c->ev_pos < c->ev_len) {
            int k = dt_drain_touch(ui, c);
            if (k != TG_UI_NONE) return k;
        }
        int64_t now = tgc_mono_ms();
        if (now - ui->served_ms >= 50) {
            answer_screencap(ui);
            ui_state_poll(ui);
            ui->served_ms = now;
        }
        if (end >= 0 && now >= end) return TG_UI_NONE;
        if (DT.display_dispatch_pending(c->display) < 0) return TG_UI_EXIT;

        struct pollfd pf[2];
        int nfds = 1;
        pf[0] = (struct pollfd){ .fd = DT.display_get_fd(c->display), .events = POLLIN };
        if (DT.display_flush(c->display) < 0) {
            if (errno != EAGAIN) return TG_UI_EXIT;
            pf[0].events |= POLLOUT;
        }
        if (c->touch_fd >= 0) {
            pf[1] = (struct pollfd){ .fd = c->touch_fd, .events = POLLIN };
            nfds = 2;
        }
        int wait = end >= 0 && end - now < 50 ? (int)(end - now) : 50;
        int r = poll(pf, (nfds_t)nfds, wait);
        if (r < 0 && errno != EINTR) return TG_UI_EXIT;
        if (r <= 0) continue;
        if (pf[0].revents & (POLLIN | POLLERR | POLLHUP))
            if (DT.display_dispatch(c->display) < 0) return TG_UI_EXIT;
        if (nfds == 2 && (pf[1].revents & (POLLERR | POLLHUP | POLLNVAL))) {
            close(c->touch_fd);
            c->touch_fd = -1;
        }
        if (nfds == 2 && (pf[1].revents & POLLIN)) {
            int k = dt_drain_touch(ui, c);
            if (k != TG_UI_NONE) return k;
        }
    }
    return TG_UI_EXIT;
}
