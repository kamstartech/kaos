/* kaos-kwin-capture: KWin's virtual screen -> kaos-display-bridge, and touch back
 *
 * The picture comes from zkde_screencast (PipeWire), touch goes in through fake_input.
 * Frames, PipeWire and reading kaos-touch are shared with kaos-gnome-capture.c.
 * Build: see PKGBUILD
 */
#define KAOS_KWIN
#include "kaos-gnome-capture.c"
#include "kwin-direct.h"

#include <poll.h>
#include <wayland-client.h>
#include "fake-input-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"
#include "zkde-screencast-unstable-v1-client-protocol.h"

static struct wl_display *display;
static struct wl_output *output;
static struct zxdg_output_manager_v1 *output_manager;
static struct zkde_screencast_unstable_v1 *screencast;
static struct org_kde_kwin_fake_input *fake_input;
static int logical_w, logical_h;

/* ---- touch ---- */

static void flush_touch(void) {
    gboolean sent = FALSE;
    if (!logical_w || !logical_h) return;
    for (uint32_t i = 0; i < MAX_SLOTS; i++) {
        struct slot *s = &slots[i];
        // KWin counts in scaled units, not in pixels
        wl_fixed_t x = wl_fixed_from_double((double)s->x * (logical_w - 1) / touch_max_x);
        wl_fixed_t y = wl_fixed_from_double((double)s->y * (logical_h - 1) / touch_max_y);
        if (s->active && !s->was_active) org_kde_kwin_fake_input_touch_down(fake_input, i, x, y);
        else if (!s->active && s->was_active) org_kde_kwin_fake_input_touch_up(fake_input, i);
        else if (s->active && s->moved) org_kde_kwin_fake_input_touch_motion(fake_input, i, x, y);
        else continue;
        sent = TRUE;
        s->was_active = s->active;
        s->moved = FALSE;
    }
    if (!sent) return;
    org_kde_kwin_fake_input_touch_frame(fake_input);
    wl_display_flush(display);
}

/* ---- KWin ---- */

static void on_global(void *data, struct wl_registry *reg, uint32_t id, const char *iface, uint32_t version) {
    if (!strcmp(iface, wl_output_interface.name) && !output)
        output = wl_registry_bind(reg, id, &wl_output_interface, 1);
    else if (!strcmp(iface, zxdg_output_manager_v1_interface.name))
        output_manager = wl_registry_bind(reg, id, &zxdg_output_manager_v1_interface, 1);
    else if (!strcmp(iface, org_kde_kwin_fake_input_interface.name) && version >= 2)
        fake_input = wl_registry_bind(reg, id, &org_kde_kwin_fake_input_interface, 2);
    else if (!strcmp(iface, zkde_screencast_unstable_v1_interface.name)) // from version 6 the node number is no longer sent
        screencast = wl_registry_bind(reg, id, &zkde_screencast_unstable_v1_interface, MIN(version, 5));
}

static void on_global_remove(void *data, struct wl_registry *reg, uint32_t id) {}

static const struct wl_registry_listener registry_listener = {on_global, on_global_remove};

static void on_logical_position(void *data, struct zxdg_output_v1 *o, int32_t x, int32_t y) {}

static void on_logical_size(void *data, struct zxdg_output_v1 *o, int32_t w, int32_t h) {
    LOG("KWin's screen is %dx%d units", w, h);
    logical_w = w;
    logical_h = h;
}

static void on_output_done(void *data, struct zxdg_output_v1 *o) {}
static void on_output_text(void *data, struct zxdg_output_v1 *o, const char *text) {}

static const struct zxdg_output_v1_listener output_listener = {
    on_logical_position, on_logical_size, on_output_done, on_output_text, on_output_text,
};

static void on_stream_closed(void *data, struct zkde_screencast_stream_unstable_v1 *s) {
    quit("KWin closed the picture stream");
}

static void on_stream_created(void *data, struct zkde_screencast_stream_unstable_v1 *s, uint32_t node) {
    if (!stream && !start_stream(node)) quit("No picture stream");
}

static void on_stream_failed(void *data, struct zkde_screencast_stream_unstable_v1 *s, const char *error) {
    LOG("KWin: %s", error);
    quit("No picture stream");
}

static const struct zkde_screencast_stream_unstable_v1_listener stream_listener = {
    .closed = on_stream_closed,
    .created = on_stream_created,
    .failed = on_stream_failed,
};

static gboolean on_wayland(gint fd, GIOCondition cond, gpointer data) {
    if (wl_display_dispatch(display) >= 0 && wl_display_flush(display) >= 0) return G_SOURCE_CONTINUE;
    quit("Lost KWin");
    return G_SOURCE_REMOVE;
}

static gboolean on_no_picture(gpointer data) {
    if (!last_sent) quit("No picture after 20 seconds");
    return G_SOURCE_REMOVE;
}

static gboolean on_signal(gpointer data) {
    exit_code = 0;
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

static gboolean connect_kwin(int seconds) {
    for (int i = 0; i < seconds * 2 && !(display = wl_display_connect(NULL)); i++) g_usleep(500000);
    if (!display) {
        LOG("KWin didn't appear");
        return FALSE;
    }
    wl_registry_add_listener(wl_display_get_registry(display), &registry_listener, NULL);
    wl_display_roundtrip(display);
    if (!output || !output_manager || !screencast || !fake_input) {
        LOG("KWin doesn't offer:%s%s%s%s", output ? "" : " a screen", output_manager ? "" : " xdg-output",
            screencast ? "" : " the picture", fake_input ? "" : " touch");
        return FALSE;
    }
    zxdg_output_v1_add_listener(zxdg_output_manager_v1_get_xdg_output(output_manager, output), &output_listener, NULL);
    org_kde_kwin_fake_input_authenticate(fake_input, "Kaos", "Touch from the phone's screen");
    zkde_screencast_stream_unstable_v1_add_listener(
        zkde_screencast_unstable_v1_stream_output(screencast, output, ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_HIDDEN),
        &stream_listener, NULL);
    return TRUE;
}

int main(int argc, char **argv) {
    timing = getenv("KAOS_TIMING") != NULL;
    stats_us = g_get_monotonic_time();
    pw_init(&argc, &argv);
    loop = g_main_loop_new(NULL, FALSE);
    direct_init();
    if (!connect_bridge() || !connect_kwin(60)) return 1;
    g_unix_fd_add(sock_fd, G_IO_IN | G_IO_ERR | G_IO_HUP, on_ack, NULL);
    open_touch();
    wl_display_roundtrip(display);
    g_unix_fd_add(wl_display_get_fd(display), G_IO_IN | G_IO_ERR | G_IO_HUP, on_wayland, NULL);
    g_timeout_add(100, on_idle_tick, NULL);
    g_timeout_add_seconds(20, on_no_picture, NULL);
    g_unix_signal_add(SIGTERM, on_signal, NULL);
    g_unix_signal_add(SIGINT, on_signal, NULL);
    g_main_loop_run(loop);
    return exit_code;
}
