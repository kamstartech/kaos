/* kaos-gnome-capture: headless GNOME Shell -> kaos-display-bridge, and touch back
 *
 * mutter has no wlr-screencopy, so kaos-ui-capture.cpp can't be used with GNOME.
 * This records the virtual monitor through org.gnome.Mutter.ScreenCast (PipeWire)
 * and speaks the same KFR1 protocol to /dev/socket/kaos_ui.sock. Headless mutter
 * also ignores libinput, so kaos-touch events go in through RemoteDesktop.
 * Installed as /usr/local/bin/kaos-ui-capture, the name the Android app looks for.
 * arch/plasma-session/kaos-kwin-capture.c includes this file for everything but the GNOME parts.
 *
 * Build: gcc -O3 -Wall -o kaos-ui-capture kaos-gnome-capture.c \
 *            $(pkg-config --cflags --libs libpipewire-0.3 gio-2.0 gio-unix-2.0)
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <gio/gio.h>
#include <glib-unix.h>
#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>

#define FRAME_SOCKET_PATH "/dev/socket/kaos_ui.sock"
#define SC "org.gnome.Mutter.ScreenCast"
#define SC_PATH "/org/gnome/Mutter/ScreenCast"
#define RD "org.gnome.Mutter.RemoteDesktop"
#define RD_PATH "/org/gnome/Mutter/RemoteDesktop"
#define LOG(fmt, ...) fprintf(stderr, "KaosGnomeCapture: " fmt "\n", ##__VA_ARGS__)
#define IDLE_RESEND_MS 500
#define MAX_SLOTS 16

struct frame_hdr { char magic[4]; uint32_t seq, width, height, stride; };

struct out_buf { int fd; uint8_t *data; size_t size; uint32_t seq; gboolean inflight; };

struct slot { gboolean active, was_active, moved; int x, y; };

static GMainLoop *loop;
static int exit_code = 1;
#ifndef KAOS_KWIN
static GDBusConnection *bus;
static char *rd_session, *sc_stream;
#endif

static struct pw_loop *pwl;
static struct pw_stream *stream;
static struct pw_buffer *held;
static struct spa_video_info_raw fmt;

static int sock_fd = -1;
static struct out_buf out[2] = {{.fd = -1}, {.fd = -1}};
static struct out_buf *last_sent;
static uint32_t next_seq = 1;
static gint64 last_send_us;

static int touch_fd = -1, touch_max_x = 1, touch_max_y = 1, cur_slot;
static struct slot slots[MAX_SLOTS];

static gboolean timing;
static uint32_t n_frames, n_dropped;
static gint64 copy_us, stats_us;

static void quit(const char *why) {
    LOG("%s, exiting", why);
    g_main_loop_quit(loop);
}

#ifdef KAOS_KWIN
static struct pw_buffer *reading, *settling;
static int n_modifiers;
static uint64_t modifiers[16];
static gint64 read_us;
static void start_read(struct pw_buffer *b, struct out_buf *to, gboolean again);
static void stop_settling(void);
static void forget_buffer(struct pw_buffer *b);
static void offer_formats(void);
#endif

/* ---- frames to the bridge ---- */

static gboolean connect_bridge(void) {
    struct sockaddr_un addr = {.sun_family = AF_UNIX, .sun_path = FRAME_SOCKET_PATH};
    sock_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (sock_fd < 0 || connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        LOG("connect(%s): %s", FRAME_SOCKET_PATH, strerror(errno));
        return FALSE;
    }
    return TRUE;
}

static gboolean size_out_buf(struct out_buf *b, size_t size) {
    if (b->size == size) return TRUE;
    if (b->data) munmap(b->data, b->size);
    if (b->fd >= 0) close(b->fd);
    b->data = NULL;
    b->size = 0;
    b->fd = memfd_create("kaos-frame", MFD_CLOEXEC);
    if (b->fd < 0 || ftruncate(b->fd, size) < 0) return FALSE;
    b->data = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, b->fd, 0);
    if (b->data == MAP_FAILED) {
        b->data = NULL;
        return FALSE;
    }
    b->size = size;
    return TRUE;
}

static void send_buf(struct out_buf *b) {
    struct frame_hdr hdr = {{'K', 'F', 'R', '1'}, next_seq, fmt.size.width, fmt.size.height, fmt.size.width * 4};
    struct iovec iov = {&hdr, sizeof(hdr)};
    union { char buf[CMSG_SPACE(sizeof(int))]; struct cmsghdr align; } c = {0};
    struct msghdr msg = {.msg_iov = &iov, .msg_iovlen = 1, .msg_control = c.buf, .msg_controllen = sizeof(c.buf)};
    struct cmsghdr *cm = CMSG_FIRSTHDR(&msg);
    cm->cmsg_level = SOL_SOCKET;
    cm->cmsg_type = SCM_RIGHTS;
    cm->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cm), &b->fd, sizeof(int));
    if (sendmsg(sock_fd, &msg, MSG_NOSIGNAL) != (ssize_t)sizeof(hdr)) {
        quit("Lost the display bridge");
        return;
    }
    b->seq = next_seq++;
    b->inflight = TRUE;
    last_sent = b;
    last_send_us = g_get_monotonic_time();
}

// The bridge samples memory bytes R,G,B,X; mutter mostly gives B,G,R,X
static void copy_frame(uint8_t *dst, const uint8_t *src, int src_stride) {
    const uint32_t w = fmt.size.width, h = fmt.size.height;
    const gboolean swap = fmt.format == SPA_VIDEO_FORMAT_BGRx || fmt.format == SPA_VIDEO_FORMAT_BGRA;
    for (uint32_t y = 0; y < h; y++) {
        const uint32_t *restrict s = (const uint32_t *)(src + (ptrdiff_t)y * src_stride);
        uint32_t *restrict d = (uint32_t *)(dst + (size_t)y * w * 4);
        if (!swap) {
            memcpy(d, s, w * 4);
            continue;
        }
        for (uint32_t x = 0; x < w; x++)
            d[x] = (s[x] & 0xff00ff00u) | ((s[x] & 0xffu) << 16) | ((s[x] >> 16) & 0xffu);
    }
}

// Sends the newest frame as soon as the bridge has given a buffer back
static void flush_held(void) {
    struct out_buf *b = !out[0].inflight ? &out[0] : !out[1].inflight ? &out[1] : NULL;
    if (!held || !b) return;
#ifdef KAOS_KWIN
    if (reading) return;
    if (held->buffer->datas[0].type == SPA_DATA_DmaBuf) {
        struct pw_buffer *newest = held;
        held = NULL;
        if (!(newest->buffer->datas[0].chunk->flags & SPA_CHUNK_FLAG_CORRUPTED)) start_read(newest, b, FALSE);
        else pw_stream_queue_buffer(stream, newest);
        return;
    }
#endif
    struct spa_data *d = &held->buffer->datas[0];
    const int stride = d->chunk->stride ? d->chunk->stride : (int)fmt.size.width * 4;
    const size_t need = (size_t)stride * fmt.size.height;
    if (d->data && d->chunk->size && !(d->chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) && d->maxsize >= need) {
        gint64 t0 = g_get_monotonic_time();
        if (!size_out_buf(b, (size_t)fmt.size.width * 4 * fmt.size.height)) {
            quit("Out of memory for frames");
            return;
        }
        copy_frame(b->data, (const uint8_t *)d->data + d->chunk->offset, stride);
        copy_us += g_get_monotonic_time() - t0;
        n_frames++;
        send_buf(b);
    }
    pw_stream_queue_buffer(stream, held);
    held = NULL;
}

static gboolean on_ack(gint fd, GIOCondition cond, gpointer data) {
    uint32_t ack;
    ssize_t n;
    while ((n = recv(fd, &ack, sizeof(ack), MSG_DONTWAIT)) == (ssize_t)sizeof(ack))
        for (int i = 0; i < 2; i++)
            if (out[i].inflight && out[i].seq == ack) out[i].inflight = FALSE;
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
        quit("The display bridge closed the connection");
        return G_SOURCE_REMOVE;
    }
    flush_held();
    return G_SOURCE_CONTINUE;
}

// GNOME sends nothing while the picture is still, but the bridge needs one when it is shown again
static gboolean on_idle_tick(gpointer data) {
    gint64 now = g_get_monotonic_time();
    if (last_sent && !out[0].inflight && !out[1].inflight && now - last_send_us > IDLE_RESEND_MS * 1000)
        send_buf(last_sent);
    if (timing && now - stats_us > 5 * G_USEC_PER_SEC) {
        if (n_frames)
            LOG("TIMING %.1f fps, copy %.1f ms, %u skipped", n_frames * 1e6 / (now - stats_us),
                copy_us / 1000.0 / n_frames, n_dropped);
#ifdef KAOS_KWIN
        if (read_us && n_frames) LOG("TIMING direct, waited %.1f ms for the graphics chip", read_us / 1000.0 / n_frames);
        read_us = 0;
#endif
        n_frames = n_dropped = 0;
        copy_us = 0;
        stats_us = now;
    }
    return G_SOURCE_CONTINUE;
}

/* ---- PipeWire ---- */

static void on_process(void *data) {
    struct pw_buffer *b;
    while ((b = pw_stream_dequeue_buffer(stream))) {
        if (held) {
            pw_stream_queue_buffer(stream, held);
            n_dropped++;
        }
        held = b;
    }
#ifdef KAOS_KWIN
    if (held) stop_settling();
#endif
    flush_held();
}

static void on_param_changed(void *data, uint32_t id, const struct spa_pod *param) {
    uint8_t buf[512];
    struct spa_pod_builder pb = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    const struct spa_pod *params[1];
    if (!param || id != SPA_PARAM_Format || spa_format_video_raw_parse(param, &fmt) < 0) return;
    LOG("Stream is %ux%u, format %u", fmt.size.width, fmt.size.height, fmt.format);
    last_sent = NULL;
    int types = (1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr);
#ifdef KAOS_KWIN
    if (spa_pod_find_prop(param, NULL, SPA_FORMAT_VIDEO_modifier)) {
        types = 1 << SPA_DATA_DmaBuf;
        LOG("Direct from graphics memory, layout 0x%llx", (unsigned long long)fmt.modifier);
    }
#endif
    params[0] = spa_pod_builder_add_object(&pb, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
        SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(4, 2, 8),
        SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(types));
    pw_stream_update_params(stream, params, 1);
}

static void on_remove_buffer(void *data, struct pw_buffer *b) {
    if (held == b) held = NULL;
#ifdef KAOS_KWIN
    forget_buffer(b);
#endif
}

static void on_state(void *data, enum pw_stream_state old, enum pw_stream_state state, const char *err) {
    LOG("Stream %s%s%s", pw_stream_state_as_string(state), err ? ": " : "", err ? err : "");
    if (state == PW_STREAM_STATE_ERROR || (state == PW_STREAM_STATE_UNCONNECTED && old != state))
        quit("The picture stream ended");
}

static const struct pw_stream_events stream_events = {
    PW_VERSION_STREAM_EVENTS,
    .process = on_process,
    .param_changed = on_param_changed,
    .remove_buffer = on_remove_buffer,
    .state_changed = on_state,
};

static gboolean on_pw_fd(gint fd, GIOCondition cond, gpointer data) {
    pw_loop_iterate(pwl, 0);
    return G_SOURCE_CONTINUE;
}

#define FORMAT_PROPS \
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), \
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), \
        SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBx, \
            SPA_VIDEO_FORMAT_RGBA, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA), \
        SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&SPA_RECTANGLE(1080, 2340), \
            &SPA_RECTANGLE(1, 1), &SPA_RECTANGLE(8192, 8192)), \
        SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&SPA_FRACTION(0, 1)), \
        SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&SPA_FRACTION(60, 1), \
            &SPA_FRACTION(1, 1), &SPA_FRACTION(120, 1))

static int build_formats(struct spa_pod_builder *pb, const struct spa_pod **params) {
    int n = 0;
#ifdef KAOS_KWIN
    if (n_modifiers) {
        struct spa_pod_frame f[2];
        spa_pod_builder_push_object(pb, &f[0], SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
        spa_pod_builder_add(pb, FORMAT_PROPS, 0);
        spa_pod_builder_prop(pb, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY | SPA_POD_PROP_FLAG_DONT_FIXATE);
        spa_pod_builder_push_choice(pb, &f[1], SPA_CHOICE_Enum, 0);
        spa_pod_builder_long(pb, modifiers[0]);
        for (int i = 0; i < n_modifiers; i++) spa_pod_builder_long(pb, modifiers[i]);
        spa_pod_builder_pop(pb, &f[1]);
        params[n++] = spa_pod_builder_pop(pb, &f[0]);
    }
#endif
    params[n++] = spa_pod_builder_add_object(pb, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, FORMAT_PROPS);
    return n;
}

#ifdef KAOS_KWIN
static void offer_formats(void) {
    uint8_t buf[2048];
    struct spa_pod_builder pb = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    const struct spa_pod *params[2];
    pw_stream_update_params(stream, params, build_formats(&pb, params));
}
#endif

static gboolean start_stream(uint32_t node) {
    static struct spa_hook hook;
    uint8_t buf[2048];
    struct spa_pod_builder pb = SPA_POD_BUILDER_INIT(buf, sizeof(buf));
    const struct spa_pod *params[2];
    int n;

    pwl = pw_loop_new(NULL);
    struct pw_context *ctx = pw_context_new(pwl, NULL, 0);
    struct pw_core *core = ctx ? pw_context_connect(ctx, NULL, 0) : NULL;
    if (!core) {
        LOG("Can't connect to PipeWire: %s", strerror(errno));
        return FALSE;
    }
    stream = pw_stream_new(core, "kaos-display", pw_properties_new(PW_KEY_MEDIA_TYPE, "Video",
        PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Screen", NULL));
    pw_stream_add_listener(stream, &hook, &stream_events, NULL);
    n = build_formats(&pb, params);
    if (pw_stream_connect(stream, PW_DIRECTION_INPUT, node,
                          PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS, params, n) < 0) {
        LOG("Can't connect the stream");
        return FALSE;
    }
    pw_loop_enter(pwl);
    g_unix_fd_add(pw_loop_get_fd(pwl), G_IO_IN, on_pw_fd, NULL);
    pw_loop_iterate(pwl, 0);
    return TRUE;
}

/* ---- touch ---- */

#ifdef KAOS_KWIN
static void flush_touch(void);
#else
static void rd_notify(const char *method, GVariant *args) {
    g_dbus_connection_call(bus, RD, rd_session, RD ".Session", method, args, NULL,
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, -1, NULL, NULL, NULL);
}

static void flush_touch(void) {
    if (!fmt.size.width) return;
    for (uint32_t i = 0; i < MAX_SLOTS; i++) {
        struct slot *s = &slots[i];
        double x = (double)s->x * (fmt.size.width - 1) / touch_max_x;
        double y = (double)s->y * (fmt.size.height - 1) / touch_max_y;
        if (s->active && !s->was_active)
            rd_notify("NotifyTouchDown", g_variant_new("(sudd)", sc_stream, i, x, y));
        else if (!s->active && s->was_active)
            rd_notify("NotifyTouchUp", g_variant_new("(u)", i));
        else if (s->active && s->moved)
            rd_notify("NotifyTouchMotion", g_variant_new("(sudd)", sc_stream, i, x, y));
        s->was_active = s->active;
        s->moved = FALSE;
    }
}

#endif

static gboolean on_touch(gint fd, GIOCondition cond, gpointer data) {
    struct input_event ev[64];
    ssize_t n;
    while ((n = read(fd, ev, sizeof(ev))) > 0) {
        for (size_t i = 0; i < n / sizeof(ev[0]); i++) {
            if (ev[i].type == EV_SYN && ev[i].code == SYN_REPORT) flush_touch();
            if (ev[i].type != EV_ABS) continue;
            if (ev[i].code == ABS_MT_SLOT) cur_slot = ev[i].value;
            if (cur_slot < 0 || cur_slot >= MAX_SLOTS) continue;
            struct slot *s = &slots[cur_slot];
            if (ev[i].code == ABS_MT_TRACKING_ID) s->active = ev[i].value >= 0;
            if (ev[i].code == ABS_MT_POSITION_X) { s->x = ev[i].value; s->moved = TRUE; }
            if (ev[i].code == ABS_MT_POSITION_Y) { s->y = ev[i].value; s->moved = TRUE; }
        }
    }
    if (n < 0 && errno != EAGAIN && errno != EINTR) {
        quit("Lost the touch device");
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void open_touch(void) {
    glob_t gl;
    if (glob("/dev/input/event*", 0, NULL, &gl) == 0) {
        for (size_t i = 0; i < gl.gl_pathc && touch_fd < 0; i++) {
            char name[64] = "";
            struct input_absinfo ax, ay;
            int fd = open(gl.gl_pathv[i], O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;
            if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 && !strcmp(name, "kaos-touch") &&
                ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax) >= 0 && ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay) >= 0) {
                touch_fd = fd;
                touch_max_x = MAX(ax.maximum, 1);
                touch_max_y = MAX(ay.maximum, 1);
            } else {
                close(fd);
            }
        }
        globfree(&gl);
    }
    if (touch_fd < 0) LOG("No kaos-touch device, touch won't work");
    else g_unix_fd_add(touch_fd, G_IO_IN | G_IO_ERR | G_IO_HUP, on_touch, NULL);
}

#ifndef KAOS_KWIN
/* ---- mutter ---- */

static GVariant *call(const char *dest, const char *path, const char *iface, const char *method, GVariant *args) {
    GError *err = NULL;
    GVariant *r = g_dbus_connection_call_sync(bus, dest, path, iface, method, args, NULL,
                                              G_DBUS_CALL_FLAGS_NO_AUTO_START, 10000, NULL, &err);
    if (!r) {
        LOG("%s.%s: %s", iface, method, err->message);
        g_error_free(err);
    }
    return r;
}

static char *call_path(const char *dest, const char *path, const char *iface, const char *method, GVariant *args) {
    GVariant *r = call(dest, path, iface, method, args);
    char *p = NULL;
    if (r) {
        g_variant_get(r, "(o)", &p);
        g_variant_unref(r);
    }
    return p;
}

static gboolean wait_for_mutter(int seconds) {
    for (int i = 0; i < seconds * 2; i++) {
        gboolean has = FALSE;
        GVariant *r = call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                           "NameHasOwner", g_variant_new("(s)", SC));
        if (!r) return FALSE;
        g_variant_get(r, "(b)", &has);
        g_variant_unref(r);
        if (has) return TRUE;
        g_usleep(500000);
    }
    LOG("GNOME Shell didn't appear");
    return FALSE;
}

static void on_node(GDBusConnection *c, const char *sender, const char *path, const char *iface,
                    const char *sig, GVariant *args, gpointer data) {
    uint32_t node;
    g_variant_get(args, "(u)", &node);
    if (!stream && !start_stream(node)) quit("No picture stream");
}

static void on_closed(GDBusConnection *c, const char *sender, const char *path, const char *iface,
                      const char *sig, GVariant *args, gpointer data) {
    quit("GNOME closed the session");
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

static gboolean start_session(const char *connector) {
    GVariant *r, *id = NULL;
    GVariantBuilder opts;
    if (!(rd_session = call_path(RD, RD_PATH, RD, "CreateSession", NULL))) return FALSE;
    if (!(r = call(RD, rd_session, "org.freedesktop.DBus.Properties", "Get",
                   g_variant_new("(ss)", RD ".Session", "SessionId")))) return FALSE;
    g_variant_get(r, "(v)", &id);
    g_variant_builder_init(&opts, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&opts, "{sv}", "remote-desktop-session-id", id);
    char *sc = call_path(SC, SC_PATH, SC, "CreateSession", g_variant_new("(a{sv})", &opts));
    if (!sc) return FALSE;
    g_variant_builder_init(&opts, G_VARIANT_TYPE("a{sv}"));
    sc_stream = call_path(SC, sc, SC ".Session", "RecordMonitor", g_variant_new("(sa{sv})", connector, &opts));
    if (!sc_stream) return FALSE;
    g_dbus_connection_signal_subscribe(bus, SC, SC ".Stream", "PipeWireStreamAdded", sc_stream, NULL, 0, on_node, NULL, NULL);
    g_dbus_connection_signal_subscribe(bus, RD, RD ".Session", "Closed", rd_session, NULL, 0, on_closed, NULL, NULL);
    r = call(RD, rd_session, RD ".Session", "Start", NULL);
    return r != NULL;
}

int main(int argc, char **argv) {
    GError *err = NULL;
    const char *connector = argc > 1 ? argv[1] : "Meta-0";
    timing = getenv("KAOS_TIMING") != NULL;
    stats_us = g_get_monotonic_time();
    pw_init(&argc, &argv);
    loop = g_main_loop_new(NULL, FALSE);
    if (!(bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &err))) {
        LOG("No session bus: %s", err->message);
        return 1;
    }
    if (!wait_for_mutter(60) || !connect_bridge()) return 1;
    g_unix_fd_add(sock_fd, G_IO_IN | G_IO_ERR | G_IO_HUP, on_ack, NULL);
    open_touch();
    if (!start_session(connector)) return 1;
    g_timeout_add(100, on_idle_tick, NULL);
    g_timeout_add_seconds(20, on_no_picture, NULL);
    g_unix_signal_add(SIGTERM, on_signal, NULL);
    g_unix_signal_add(SIGINT, on_signal, NULL);
    g_main_loop_run(loop);
    return exit_code;
}
#endif
