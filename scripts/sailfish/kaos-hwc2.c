/* kaos-hwc2: stands in for libhybris's libhwc2.so.1 beside Android.
 *
 * SailfishOS's qt5-qpa-hwcomposer-plugin hands every finished frame to this
 * API. Beside Android the real composer belongs to SurfaceFlinger, so frames
 * go to kaos-display-bridge over /dev/socket/kaos_ui.sock instead (KFR1
 * format, see kaos-ui-capture.cpp). Never installed over the real library:
 * cold boot keeps using that one.
 *
 * gcc -O2 -Wall -fPIC -shared -Wl,-soname,libhwc2.so.1 -o libhwc2.so.1 kaos-hwc2.c -ldl -lpthread
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <linux/dma-buf.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define LOG(fmt, ...) fprintf(stderr, "kaos-hwc2: " fmt "\n", ##__VA_ARGS__)
#define SOCKET_PATH "/dev/socket/kaos_ui.sock"
#define VSYNC_NS 16666667
#define RESEND_MS 500
#define MAX_SLOTS 8
#define USAGE_SW_READ_OFTEN 0x3
#define USAGE_HW_FB 0x1000

typedef uint64_t display_t;
typedef struct { int version, num_fds, num_ints, data[]; } native_handle;
typedef struct {
    struct { int magic, version; void *reserved[4]; void (*inc)(void *), (*dec)(void *); } common;
    int width, height, stride, format, usage_deprecated;
    uintptr_t layers;
    void *reserved[1];
    const native_handle *handle;
} window_buffer;
typedef struct listener {
    void (*vsync)(struct listener *, int32_t, display_t, int64_t);
    void (*hotplug)(struct listener *, int32_t, display_t, bool, bool);
    void (*refresh)(struct listener *, int32_t, display_t);
} listener;
typedef struct { uint32_t id; display_t display; int32_t width, height; int64_t vsync; float dpi_x, dpi_y; } config;
typedef struct { char magic[4]; uint32_t seq, width, height, stride; } frame_header;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static listener *client;
static int client_seq;
static bool vsync_on, power_on = true;

static struct { void *map; size_t size; int fd, stride, width, height; uint64_t id; } slots[MAX_SLOTS];
static int slot_buffer[MAX_SLOTS], next_buffer;
static struct { int fd; uint8_t *map; uint32_t inflight; } out[2] = {{-1}, {-1}};
static int out_w, out_h, last_out = -1, sock = -1;
static uint32_t seq;
static int64_t last_send, last_try;

static int64_t now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

/* Everything below up to the vsync thread runs with the lock held */
static void drop_connection(void) {
    if (sock >= 0) close(sock);
    sock = -1;
    out[0].inflight = out[1].inflight = 0;
}

static bool ensure_connected(void) {
    if (sock >= 0) return true;
    if (now_ns() - last_try < RESEND_MS * 1000000LL) return false;
    last_try = now_ns();
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = SOCKET_PATH};
    sock = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (sock >= 0 && connect(sock, (struct sockaddr *)&a, sizeof a) == 0) {
        LOG("connected to the Kaos app's display");
        return true;
    }
    drop_connection();
    return false;
}

static void read_acks(int timeout_ms) {
    struct pollfd p = {sock, POLLIN, 0};
    while (sock >= 0 && poll(&p, 1, timeout_ms) > 0) {
        uint32_t ack;
        if (recv(sock, &ack, sizeof ack, MSG_WAITALL) != sizeof ack) { drop_connection(); return; }
        for (int i = 0; i < 2; i++) if (out[i].inflight == ack) out[i].inflight = 0;
        timeout_ms = 0;
    }
}

static void send_out(int i) {
    if (++seq == 0) seq = 1;
    frame_header h = {{'K', 'F', 'R', '1'}, seq, out_w, out_h, out_w * 4};
    struct iovec iov = {&h, sizeof h};
    union { char buf[CMSG_SPACE(sizeof(int))]; struct cmsghdr align; } c = {{0}};
    struct msghdr m = {.msg_iov = &iov, .msg_iovlen = 1, .msg_control = c.buf, .msg_controllen = sizeof c.buf};
    struct cmsghdr *cm = CMSG_FIRSTHDR(&m);
    cm->cmsg_level = SOL_SOCKET; cm->cmsg_type = SCM_RIGHTS; cm->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cm), &out[i].fd, sizeof(int));
    if (sendmsg(sock, &m, MSG_NOSIGNAL) != sizeof h) { drop_connection(); return; }
    out[i].inflight = seq;
    last_send = now_ns();
}

static bool size_outputs(int w, int h) {
    if (w == out_w && h == out_h) return true;
    drop_connection();
    for (int i = 0; i < 2; i++) {
        if (out[i].map) munmap(out[i].map, (size_t)out_w * out_h * 4);
        if (out[i].fd >= 0) close(out[i].fd);
        size_t n = (size_t)w * h * 4;
        out[i].fd = syscall(SYS_memfd_create, "kaos-frame", 1u);
        out[i].map = NULL;
        if (out[i].fd < 0 || ftruncate(out[i].fd, n)) { LOG("no memory for frames: %s", strerror(errno)); out_w = 0; return false; }
        out[i].map = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_SHARED, out[i].fd, 0);
        if (out[i].map == MAP_FAILED) { out[i].map = NULL; out_w = 0; return false; }
    }
    out_w = w; out_h = h; last_out = -1;
    return true;
}

static void show_slot(int s) {
    if (s < 0 || s >= MAX_SLOTS || !slots[s].map || !size_outputs(slots[s].width, slots[s].height)) return;
    ensure_connected();
    if (sock >= 0) read_acks(0);
    int i = !out[0].inflight && last_out != 0 ? 0 : !out[1].inflight && last_out != 1 ? 1 : -1;
    if (i < 0 && sock >= 0) {
        i = last_out == 0 ? 1 : 0;
        int64_t end = now_ns() + 200000000LL;
        while (sock >= 0 && out[i].inflight && now_ns() < end) read_acks(20);
        if (sock >= 0 && out[i].inflight) { LOG("the app stopped answering, reconnecting"); drop_connection(); }
    }
    if (i < 0) i = last_out == 0 ? 1 : 0;
    struct dma_buf_sync b = {DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ};
    ioctl(slots[s].fd, DMA_BUF_IOCTL_SYNC, &b);
    const uint8_t *from = slots[s].map;
    size_t row = (size_t)out_w * 4, step = (size_t)slots[s].stride * 4;
    if (row == step) memcpy(out[i].map, from, row * out_h);
    else for (int y = 0; y < out_h; y++) memcpy(out[i].map + y * row, from + y * step, row);
    b.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
    ioctl(slots[s].fd, DMA_BUF_IOCTL_SYNC, &b);
    last_out = i;
    if (sock >= 0) send_out(i);
}

/* Ticks at 60 Hz while Qt wants frames, and repeats the last frame so a newly opened app is never blank */
static void *vsync_thread(void *arg) {
    (void)arg;
    pthread_setname_np(pthread_self(), "kaos-vsync");
    for (int64_t next = now_ns();;) {
        pthread_mutex_lock(&lock);
        if (!vsync_on) {
            struct timespec t;
            clock_gettime(CLOCK_REALTIME, &t);
            t.tv_nsec += 250000000;
            if (t.tv_nsec >= 1000000000) { t.tv_nsec -= 1000000000; t.tv_sec++; }
            pthread_cond_timedwait(&wake, &lock, &t);
            next = now_ns();
        }
        if (last_out >= 0 && power_on && now_ns() - last_send > RESEND_MS * 1000000LL && ensure_connected()) {
            read_acks(0);
            if (sock >= 0 && !out[last_out].inflight) send_out(last_out);
        }
        bool tick = vsync_on && client;
        pthread_mutex_unlock(&lock);
        if (!tick) continue;
        next += VSYNC_NS;
        int64_t left = next - now_ns();
        if (left > 0) { struct timespec t = {0, left}; nanosleep(&t, NULL); }
        else next = now_ns();
        client->vsync(client, client_seq, 0, now_ns());
    }
    return NULL;
}

/* Frames are read by the CPU, so ask for plain cached memory instead of GPU-compressed */
int hybris_gralloc_allocate(int w, int h, int format, int usage, const native_handle **handle, uint32_t *stride) {
    static int (*real)(int, int, int, int, const native_handle **, uint32_t *);
    if (!real) real = dlsym(RTLD_NEXT, "hybris_gralloc_allocate");
    if (!real) real = dlsym(dlopen("libgralloc.so.1", RTLD_NOW), "hybris_gralloc_allocate");
    if (usage & USAGE_HW_FB) usage = (usage & ~USAGE_HW_FB) | USAGE_SW_READ_OFTEN;
    return real(w, h, format, usage, handle, stride);
}

/* --- libhwc2 API --- */
void *hwc2_compat_device_new(bool vr) { (void)vr; return calloc(1, 64); }
void hwc2_compat_device_register_callback(void *dev, listener *l, int id) {
    (void)dev;
    pthread_t t;
    client = l; client_seq = id;
    l->hotplug(l, id, 0, true, true);
    if (pthread_create(&t, NULL, vsync_thread, NULL) == 0) pthread_detach(t);
}
void hwc2_compat_device_on_hotplug(void *dev, display_t d, bool on) { (void)dev; (void)d; (void)on; }
void *hwc2_compat_device_get_display_by_id(void *dev, display_t d) { (void)dev; (void)d; return calloc(1, 64); }
void hwc2_compat_device_destroy_display(void *dev, void *d) { (void)dev; free(d); }
config *hwc2_compat_display_get_active_config(void *d) {
    (void)d;
    config c = {0, 0, 1080, 2340, VSYNC_NS, 403.0f, 403.0f}, *copy = malloc(sizeof c);
    const char *s = getenv("KAOS_DISPLAY_SIZE"), *p = getenv("KAOS_DISPLAY_DPI");
    if (s) sscanf(s, "%dx%d", &c.width, &c.height);
    if (p && atof(p) > 0) c.dpi_x = c.dpi_y = atof(p);
    if (copy) *copy = c; /* the caller frees it, as with the real library */
    return copy;
}
int hwc2_compat_display_set_client_target(void *d, uint32_t slot, window_buffer *b, int32_t fence, int32_t space) {
    (void)d; (void)space;
    if (fence >= 0) { struct pollfd p = {fence, POLLIN, 0}; if (poll(&p, 1, 1000) <= 0) LOG("GPU fence timed out"); close(fence); }
    if (slot >= MAX_SLOTS) return 1;
    pthread_mutex_lock(&lock);
    if (b && b->handle && b->handle->num_fds > 0) {
        /* Mir sends every buffer through slot 0, so buffers are recognised by their handle's contents */
        uint64_t id = 1469598103934665603ULL ^ (uintptr_t)b->handle;
        for (int i = 0; i < b->handle->num_fds + b->handle->num_ints; i++) id = (id ^ (uint32_t)b->handle->data[i]) * 1099511628211ULL;
        int n = 0;
        while (n < MAX_SLOTS && !(slots[n].map && slots[n].id == id)) n++;
        if (n == MAX_SLOTS) {
            n = next_buffer; next_buffer = (next_buffer + 1) % MAX_SLOTS;
            if (slots[n].map) { munmap(slots[n].map, slots[n].size); close(slots[n].fd); slots[n].map = NULL; }
            size_t size = (size_t)b->stride * b->height * 4;
            int fd = dup(b->handle->data[0]);
            void *m = mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0);
            if (m == MAP_FAILED) { LOG("cannot read a frame buffer: %s", strerror(errno)); close(fd); }
            else { slots[n].map = m; slots[n].size = size; slots[n].fd = fd; slots[n].stride = b->stride; slots[n].width = b->width; slots[n].height = b->height; slots[n].id = id; }
            LOG("buffer %d: %dx%d stride %d format %d", n, b->width, b->height, b->stride, b->format);
        }
        slot_buffer[slot] = n;
    }
    show_slot(slot_buffer[slot]);
    pthread_mutex_unlock(&lock);
    return 0;
}
int hwc2_compat_display_set_power_mode(void *d, int mode) { (void)d; pthread_mutex_lock(&lock); power_on = mode != 0; pthread_mutex_unlock(&lock); return 0; }
int hwc2_compat_display_set_vsync_enabled(void *d, int on) {
    (void)d;
    pthread_mutex_lock(&lock); vsync_on = on == 1; pthread_cond_signal(&wake); pthread_mutex_unlock(&lock);
    return 0;
}
int hwc2_compat_display_validate(void *d, uint32_t *types, uint32_t *requests) { (void)d; *types = *requests = 0; return 0; }
int hwc2_compat_display_accept_changes(void *d) { (void)d; return 0; }
int hwc2_compat_display_present(void *d, int32_t *fence) { (void)d; *fence = -1; return 0; }
void *hwc2_compat_display_create_layer(void *d) { (void)d; return calloc(1, 64); }
void hwc2_compat_display_destroy_layer(void *d, void *l) { (void)d; free(l); }
int hwc2_compat_layer_set_composition_type(void *l, int t) { (void)l; (void)t; return 0; }
int hwc2_compat_layer_set_blend_mode(void *l, int m) { (void)l; (void)m; return 0; }
int hwc2_compat_layer_set_source_crop(void *l, float a, float b, float c, float d) { (void)l; (void)a; (void)b; (void)c; (void)d; return 0; }
int hwc2_compat_layer_set_display_frame(void *l, int32_t a, int32_t b, int32_t c, int32_t d) { (void)l; (void)a; (void)b; (void)c; (void)d; return 0; }
int hwc2_compat_layer_set_visible_region(void *l, int32_t a, int32_t b, int32_t c, int32_t d) { (void)l; (void)a; (void)b; (void)c; (void)d; return 0; }
