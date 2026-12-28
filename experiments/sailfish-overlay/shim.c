// Test only: lets old Qt (wl_shell) open a window on a compositor that only has xdg_wm_base
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wayland-client.h>
#include "xdg-shell.h"
#define LOG(...) do { fprintf(stderr, "SHIM: " __VA_ARGS__); fputc('\n', stderr); } while (0)
#define REAL(n) ((__typeof__(&n))dlsym(RTLD_NEXT, #n))
// Apps started by Lipstick talk to Lipstick itself, so they must not inherit this library
__attribute__((constructor)) static void drop_preload(void) { setenv("LD_PRELOAD", "/tmp/kaos-tls-padding.so", 1); }
static struct wl_display *dpy;
static struct wl_proxy *shell;
struct win { struct xdg_surface *xs; struct xdg_toplevel *top; const struct wl_shell_surface_listener *l; void *data; int configured; };
static struct win *wins[16];
static int nwins;
static struct win *find(struct wl_proxy *p) { for (int i = 0; i < nwins; i++) if ((struct wl_proxy *)wins[i]->top == p) return wins[i]; return NULL; }
struct wl_display *wl_display_connect(const char *n) { struct wl_display *d = REAL(wl_display_connect)(n); if (!dpy) dpy = d; LOG("connect %p", (void *)d); return d; }

struct reg { const struct wl_registry_listener *l; void *data; };
static void r_global(void *d, struct wl_registry *r, uint32_t name, const char *i, uint32_t v) {
    struct reg *g = d;
    g->l->global(g->data, r, name, i, v);
    if (!strcmp(i, "xdg_wm_base")) g->l->global(g->data, r, name, "wl_shell", 1);
}
static void r_remove(void *d, struct wl_registry *r, uint32_t name) { struct reg *g = d; if (g->l->global_remove) g->l->global_remove(g->data, r, name); }
static const struct wl_registry_listener reg_l = { r_global, r_remove };
static void ping(void *d, struct xdg_wm_base *b, uint32_t s) { xdg_wm_base_pong(b, s); }
static const struct xdg_wm_base_listener base_l = { ping };
static void xs_conf(void *d, struct xdg_surface *x, uint32_t s) { xdg_surface_ack_configure(x, s); ((struct win *)d)->configured = 1; }
static const struct xdg_surface_listener xs_l = { xs_conf };
static void t_conf(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *st) {
    struct win *x = d; LOG("configure %dx%d", w, h);
    if (x->l && w > 0 && h > 0) x->l->configure(x->data, (struct wl_shell_surface *)t, 0, w, h);
}
static void t_close(void *d, struct xdg_toplevel *t) { LOG("close"); }
static const struct xdg_toplevel_listener t_l = { .configure = t_conf, .close = t_close };

// phoc's headless output says 0 mm, which Sailfish takes for a tablet; report the phone's real size
struct out { const struct wl_output_listener *l; void *data; };
static void o_geo(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t w, int32_t h, int32_t sp, const char *mk, const char *md, int32_t tr) { struct out *u = d; u->l->geometry(u->data, o, x, y, w > 0 ? w : 68, h > 0 ? h : 147, sp, mk, md, tr); }
static void o_mode(void *d, struct wl_output *o, uint32_t f, int32_t w, int32_t h, int32_t r) { struct out *u = d; u->l->mode(u->data, o, f, w, h, r); }
static void o_done(void *d, struct wl_output *o) { struct out *u = d; if (u->l->done) u->l->done(u->data, o); }
static void o_scale(void *d, struct wl_output *o, int32_t s) { struct out *u = d; if (u->l->scale) u->l->scale(u->data, o, s); }
static const struct wl_output_listener out_l = { .geometry = o_geo, .mode = o_mode, .done = o_done, .scale = o_scale };

int wl_proxy_add_listener(struct wl_proxy *p, void (**impl)(void), void *data) {
    __typeof__(&wl_proxy_add_listener) real = REAL(wl_proxy_add_listener);
    struct win *w = find(p);
    if (w) { w->l = (void *)impl; w->data = data; return 0; }
    if (!strcmp(wl_proxy_get_class(p), "wl_registry") && impl != (void *)&reg_l) {
        struct reg *g = malloc(sizeof *g); g->l = (void *)impl; g->data = data;
        return real(p, (void *)&reg_l, g);
    }
    if (!strcmp(wl_proxy_get_class(p), "wl_output") && wl_proxy_get_version(p) <= 3) {
        struct out *u = malloc(sizeof *u); u->l = (void *)impl; u->data = data;
        return real(p, (void *)&out_l, u);
    }
    return real(p, impl, data);
}

static struct wl_proxy *make_window(struct wl_surface *s) {
    __typeof__(&wl_proxy_add_listener) add = REAL(wl_proxy_add_listener);
    struct win *w = calloc(1, sizeof *w);
    struct wl_event_queue *q = wl_display_create_queue(dpy);
    struct xdg_wm_base *b = wl_proxy_create_wrapper(shell);
    wl_proxy_set_queue((struct wl_proxy *)b, q);
    w->xs = xdg_wm_base_get_xdg_surface(b, s); add((struct wl_proxy *)w->xs, (void *)&xs_l, w);
    w->top = xdg_surface_get_toplevel(w->xs); add((struct wl_proxy *)w->top, (void *)&t_l, w);
    xdg_toplevel_set_app_id(w->top, "lipstick"); xdg_toplevel_set_title(w->top, "Sailfish OS"); xdg_toplevel_set_fullscreen(w->top, NULL);
    wl_surface_commit(s);
    for (int i = 0; i < 20 && !w->configured; i++) wl_display_roundtrip_queue(dpy, q);
    LOG("window ready, configured=%d", w->configured);
    wl_proxy_set_queue((struct wl_proxy *)w->xs, NULL); wl_proxy_set_queue((struct wl_proxy *)w->top, NULL);
    wl_proxy_wrapper_destroy(b);
    if (nwins < 16) wins[nwins++] = w;
    return (struct wl_proxy *)w->top;
}

struct wl_proxy *wl_proxy_marshal_flags(struct wl_proxy *p, uint32_t op, const struct wl_interface *iface, uint32_t ver, uint32_t flags, ...) {
    static __typeof__(&wl_proxy_marshal_array_flags) real; if (!real) real = REAL(wl_proxy_marshal_array_flags);
    va_list ap; va_start(ap, flags);
    if (p == shell && shell && iface && !strcmp(iface->name, "wl_shell_surface")) {
        (void)va_arg(ap, void *); struct wl_surface *s = va_arg(ap, struct wl_surface *); va_end(ap);
        return make_window(s);
    }
    struct win *w = find(p);
    if (w) { va_end(ap); return NULL; }
    const struct wl_interface *pi = *(const struct wl_interface **)p;
    union wl_argument a[20]; int n = 0;
    for (const char *c = pi->methods[op].signature; *c; c++) switch (*c) {
        case 'i': a[n++].i = va_arg(ap, int32_t); break;
        case 'u': a[n++].u = va_arg(ap, uint32_t); break;
        case 'f': a[n++].f = va_arg(ap, wl_fixed_t); break;
        case 'h': a[n++].h = va_arg(ap, int32_t); break;
        case 's': a[n++].s = va_arg(ap, const char *); break;
        case 'o': a[n++].o = va_arg(ap, struct wl_object *); break;
        case 'n': a[n++].o = va_arg(ap, struct wl_object *); break;
        case 'a': a[n++].a = va_arg(ap, struct wl_array *); break;
    }
    va_end(ap);
    if (iface && !strcmp(iface->name, "wl_shell") && !strcmp(pi->name, "wl_registry")) {
        a[1].s = "xdg_wm_base"; a[2].u = 1;
        shell = real(p, op, &xdg_wm_base_interface, 1, flags, a);
        REAL(wl_proxy_add_listener)(shell, (void *)&base_l, NULL);
        LOG("wl_shell mapped to xdg_wm_base"); return shell;
    }
    return real(p, op, iface, ver, flags, a);
}

// With SF_DUMP set, save some frames as raw RGBA
unsigned eglSwapBuffers(void *d, void *s) {
    static int n; int vp[4] = {0};
    void (*gi)(unsigned, int *) = dlsym(RTLD_DEFAULT, "glGetIntegerv");
    void (*rp)(int, int, int, int, unsigned, unsigned, void *) = dlsym(RTLD_DEFAULT, "glReadPixels");
    static void *h; if (!gi || !rp) { if (!h) h = dlopen("libGLESv2.so.2", RTLD_NOW); gi = dlsym(h, "glGetIntegerv"); rp = dlsym(h, "glReadPixels"); }
    unsigned (*q)(void *, void *, int, int *) = dlsym(RTLD_NEXT, "eglQuerySurface"); static void *e; if (!q) { e = dlopen("libEGL.so.1", RTLD_NOW); q = dlsym(e, "eglQuerySurface"); }
    unsigned (*swap)(void *, void *) = dlsym(RTLD_NEXT, "eglSwapBuffers"); if (!swap) swap = dlsym(e, "eglSwapBuffers");
    int w = 0, hh = 0; q(d, s, 0x3057, &w); q(d, s, 0x3056, &hh); gi(0x0BA2, vp); n++;
    static long last; struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); long ms = ts.tv_sec * 1000 + ts.tv_nsec / 1000000; static int k;
    if (getenv("SF_DUMP") && w > 100 && ms - last > 400 && k < 40) { last = ms; k++;
        unsigned char *b = malloc(w * hh * 4); rp(0, 0, w, hh, 0x1908, 0x1401, b);
        long nz = 0; for (long i = 0; i < (long)w * hh; i++) if (b[4*i] | b[4*i+1] | b[4*i+2]) nz++;
        char f[64]; snprintf(f, sizeof f, "/run/host/sfd/f%05d_%dx%d.raw", n, w, hh); FILE *o = fopen(f, "wb"); if (o) { fwrite(b, 4, (size_t)w * hh, o); fclose(o); }
        LOG("frame %d %dx%d, %ld%% of pixels not black", n, w, hh, nz * 100 / ((long)w * hh)); free(b);
    }
    return swap(d, s);
}
