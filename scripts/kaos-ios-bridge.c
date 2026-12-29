/* kaos-ios-bridge: joins iDroid's screen link to the Kaos app's display.
 *
 *   kaos-ios-bridge PANEL_SOCKET [WIDTHxHEIGHT [BATTERY_SOCKET]]
 *                                                 pictures one way, touches and the battery level the other
 *   kaos-ios-bridge --run PROGRAM [ARGS...]       runs a program as Android's shell user
 *
 * iDroid side: 16-byte headers from ikernel ('IDFB' width height number, then RGBA; 'IDPW' on)
 * and 20-byte records to it ('IDTC' finger phase x y; 'IDKY' page usage down).
 * Battery: 40-byte 'IDBT' records on ikernel's battery socket, see send_battery().
 * Kaos side: KFR1 frames to kaos_ui.sock and int32[4] touches on kaos_input.sock, both from
 * kaos-display-bridge.cpp. ikernel only accepts its own user, so this runs as shell too.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define LOG(fmt, ...) fprintf(stderr, "kaos-ios-bridge: " fmt "\n", ##__VA_ARGS__)
#define DISPLAY_SOCKET "/dev/socket/kaos_ui.sock"
#define INPUT_SOCKET "/dev/socket/kaos_input.sock"
#define SHELL_ID 2000
#define INET_GROUP 3003
#define TAG(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)
#define MAX_SIDE 4096
#define RESEND_MS 500
#define ACK_LIMIT_MS 2000
#define KEY_PRESS_MS 80
#define FINGERS 10 /* the display bridge numbers fingers 0 to 9, and its wake-up tap 10 */
#define BLACK 3
#define BATTERY_CHECK_MS 5000
#define BATTERY_REFRESH_MS 60000
#ifndef POWER_DIR
#define POWER_DIR "/sys/class/power_supply/"
#endif

typedef struct { char magic[4]; uint32_t seq, width, height, stride; } frame_header;

static struct { int fd; uint8_t *map; } buf[4] = {{-1, NULL}, {-1, NULL}, {-1, NULL}, {-1, NULL}};
static uint32_t frame_w, frame_h, seq;
static int latest = -1, reading = -1, inflight = -1; /* indexes into buf */
static bool dirty = true, panel_on = true;
static int panel = -1, display = -1, listener = -1, toucher = -1;
static uint8_t header[16];
static size_t header_got, body_got;
static int64_t panel_try, display_try, last_send, key_up_at;
static bool finger_down[FINGERS];
static int screen_w = 1080, screen_h = 2340;

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static void become_shell(void) {
    gid_t inet = INET_GROUP;
    if (getuid() == SHELL_ID) return;
    if (setgroups(1, &inet) || setresgid(SHELL_ID, SHELL_ID, SHELL_ID) || setresuid(SHELL_ID, SHELL_ID, SHELL_ID)) {
        LOG("cannot switch to the shell user: %s", strerror(errno));
        exit(1);
    }
}

static int connect_to(const char *path, int flags) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof a)) { close(fd); fd = -1; }
    if (fd >= 0 && flags) fcntl(fd, F_SETFL, flags);
    return fd;
}

/* --- Pictures to the display bridge --- */
static void drop_display(void) {
    if (display >= 0) { close(display); LOG("display bridge gone"); }
    display = -1; inflight = -1; dirty = true;
}

static bool size_buffers(uint32_t w, uint32_t h) {
    if (w == frame_w && h == frame_h) return true;
    drop_display();
    size_t old = (size_t)frame_w * frame_h * 4, n = (size_t)w * h * 4;
    latest = -1;
    for (int i = 0; i < 4; i++) {
        if (buf[i].map) munmap(buf[i].map, old);
        if (buf[i].fd >= 0) close(buf[i].fd);
        buf[i].map = NULL;
        buf[i].fd = memfd_create("kaos-ios-frame", MFD_CLOEXEC);
        void *m = buf[i].fd >= 0 && !ftruncate(buf[i].fd, n) ? mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_SHARED, buf[i].fd, 0) : MAP_FAILED;
        if (m == MAP_FAILED) { LOG("no memory for pictures: %s", strerror(errno)); exit(1); }
        buf[i].map = m;
    }
    frame_w = w; frame_h = h;
    /* Untouched shared memory is zero, which the display bridge draws as black */
    return true;
}

static void present(void) {
    if (display < 0 || inflight >= 0) return;
    /* While the screen is off nothing is repeated: that silence makes the display bridge send its wake-up tap */
    if (!dirty && (!panel_on || now_ms() - last_send < RESEND_MS)) return;
    int i = panel_on && latest >= 0 ? latest : BLACK;
    if (++seq == 0) seq = 1;
    frame_header h = {{'K', 'F', 'R', '1'}, seq, frame_w, frame_h, frame_w * 4};
    struct iovec iov = {&h, sizeof h};
    union { char bytes[CMSG_SPACE(sizeof(int))]; struct cmsghdr align; } c = {{0}};
    struct msghdr m = {.msg_iov = &iov, .msg_iovlen = 1, .msg_control = c.bytes, .msg_controllen = sizeof c.bytes};
    struct cmsghdr *cm = CMSG_FIRSTHDR(&m);
    cm->cmsg_level = SOL_SOCKET; cm->cmsg_type = SCM_RIGHTS; cm->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cm), &buf[i].fd, sizeof(int));
    if (sendmsg(display, &m, MSG_NOSIGNAL) != (ssize_t)sizeof h) { drop_display(); return; }
    inflight = i; dirty = false; last_send = now_ms();
}

static void read_ack(void) {
    uint32_t ack;
    if (recv(display, &ack, sizeof ack, MSG_WAITALL) != (ssize_t)sizeof ack) { drop_display(); return; }
    if (ack == seq) inflight = -1;
}

/* --- Touches and the side button to iOS --- */
static void drop_panel(const char *why) {
    if (panel >= 0) { close(panel); LOG("iOS screen link closed: %s", why); }
    panel = -1; reading = -1; header_got = body_got = 0; key_up_at = 0;
    latest = -1; panel_on = dirty = true;
    memset(finger_down, 0, sizeof finger_down);
}

static void tell_ios(const uint32_t record[5]) {
    struct pollfd p = {panel, POLLOUT, 0};
    if (panel < 0) return;
    if (poll(&p, 1, 100) <= 0 || send(panel, record, 20, MSG_NOSIGNAL) != 20) drop_panel("it stopped taking touches");
}

static void side_button(bool down) {
    tell_ios((uint32_t[5]){TAG('I', 'D', 'K', 'Y'), 0x0C, 0x30, down, 0});
    key_up_at = down && panel >= 0 ? now_ms() + KEY_PRESS_MS : 0;
}

static void send_touch(uint32_t finger, uint32_t phase, int32_t x, int32_t y) {
    float fx = (float)x / (screen_w - 1), fy = (float)y / (screen_h - 1);
    fx = fx < 0 ? 0 : fx > 1 ? 1 : fx;
    fy = fy < 0 ? 0 : fy > 1 ? 1 : fy;
    uint32_t r[5] = {TAG('I', 'D', 'T', 'C'), finger, phase};
    memcpy(&r[3], &fx, 4); memcpy(&r[4], &fy, 4);
    tell_ios(r);
}

static void handle_touch(const int32_t t[4]) {
    int32_t action = t[0], finger = t[1];
    if (action == 0 && !panel_on) { if (!key_up_at) side_button(true); return; }
    if (finger < 0 || finger >= FINGERS) return;
    if (action == 0) { finger_down[finger] = true; send_touch(finger, 0, t[2], t[3]); }
    else if (!finger_down[finger]) return;
    else if (action == 2) send_touch(finger, 1, t[2], t[3]);
    else if (action == 1) { finger_down[finger] = false; send_touch(finger, 2, t[2], t[3]); }
}

static uint8_t touch_bytes[16 * 32];
static size_t touch_got;
static void drop_toucher(void) {
    if (toucher >= 0) close(toucher);
    toucher = -1; touch_got = 0;
    /* Phase 3 cancels a finger, so nothing stays pressed when the app goes away */
    for (int i = 0; i < FINGERS; i++) if (finger_down[i]) { finger_down[i] = false; send_touch(i, 3, 0, 0); }
}

static void read_touches(void) {
    ssize_t n = recv(toucher, touch_bytes + touch_got, sizeof touch_bytes - touch_got, 0);
    if (n <= 0) { drop_toucher(); return; }
    touch_got += n;
    size_t used = 0;
    for (; touch_got - used >= 16; used += 16) {
        int32_t t[4];
        memcpy(t, touch_bytes + used, 16);
        handle_touch(t);
    }
    memmove(touch_bytes, touch_bytes + used, touch_got - used);
    touch_got -= used;
}

/* --- Pictures from iOS --- */
static void handle_header(void) {
    uint32_t h[4];
    memcpy(h, header, 16);
    if (h[0] == TAG('I', 'D', 'F', 'B')) {
        if (!h[1] || !h[2] || h[1] > MAX_SIDE || h[2] > MAX_SIDE) { drop_panel("impossible picture size"); return; }
        if (h[1] != frame_w || h[2] != frame_h) LOG("pictures are %ux%u", h[1], h[2]);
        size_buffers(h[1], h[2]);
        for (reading = 0; reading == latest || reading == inflight; reading++) {}
        body_got = 0;
        return;
    }
    header_got = 0;
    if (h[0] == TAG('I', 'D', 'P', 'W')) {
        if (panel_on != (h[1] != 0)) { panel_on = h[1] != 0; dirty = true; LOG("iOS screen %s", panel_on ? "on" : "off"); }
    } else if ((h[0] & 0xff) != 'I') drop_panel("unknown message");
}

static void read_panel(void) {
    /* A few pieces at a time, so touches are not kept waiting behind a picture */
    for (int i = 0; i < 16 && panel >= 0; i++) {
        size_t size = (size_t)frame_w * frame_h * 4;
        ssize_t n = reading >= 0 ? recv(panel, buf[reading].map + body_got, size - body_got, 0)
                                 : recv(panel, header + header_got, sizeof header - header_got, 0);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
        if (n <= 0) { drop_panel(n ? strerror(errno) : "iOS closed it"); return; }
        if (reading < 0) {
            if ((header_got += n) == sizeof header) handle_header();
        } else if ((body_got += n) == size) {
            if (latest < 0) LOG("first picture");
            latest = reading; reading = -1; header_got = 0; dirty = true;
            present();
        }
    }
}

/* --- The phone's battery to iOS --- */
enum { CAPACITY, STATUS, PRESENT, TEMP, VOLTAGE, CURRENT, CHARGE, CYCLES, USB, PC_PORT, DC, READINGS };
static const char *const reading_files[READINGS] = {
    "battery/capacity", "battery/status", "battery/present", "battery/temp", "battery/voltage_now", "battery/current_now",
    "battery/charge_counter", "battery/cycle_count", "usb/online", "pc_port/online", "dc/online"};
static int reading_fd[READINGS], battery = -1;
static int64_t battery_try, battery_sent;
static int32_t battery_last[10];

/* Opened as root: the shell user may not be allowed to */
static void open_readings(void) {
    char path[128];
    for (int i = 0; i < READINGS; i++) {
        snprintf(path, sizeof path, POWER_DIR "%s", reading_files[i]);
        reading_fd[i] = open(path, O_RDONLY | O_CLOEXEC);
    }
}

static bool read_text(int i, char text[32]) {
    ssize_t n = reading_fd[i] >= 0 ? pread(reading_fd[i], text, 31, 0) : -1;
    text[n > 0 ? n : 0] = 0;
    return n > 0;
}

static int read_number(int i, int missing) {
    char text[32], *end;
    if (!read_text(i, text)) return missing;
    long v = strtol(text, &end, 10);
    return end == text ? missing : (int)v;
}

static int clamp(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

static void drop_battery(void) {
    if (battery >= 0) { close(battery); LOG("battery link closed"); }
    battery = -1;
}

/* Status and plugged use Android's BatteryManager numbers; ikernel silently ignores a record with a value out of range */
static void send_battery(int64_t now) {
    char status[32];
    int percent = read_number(CAPACITY, -1);
    if (percent < 0 || !read_text(STATUS, status)) return;
    int state = !strncmp(status, "Charging", 8) ? 2 : !strncmp(status, "Discharging", 11) ? 3 : !strncmp(status, "Not charging", 12) ? 4
              : !strncmp(status, "Full", 4) ? 5 : 1;
    int plugged = (read_number(USB, 0) > 0 ? 1 : 0) | (read_number(PC_PORT, 0) > 0 ? 2 : 0) | (read_number(DC, 0) > 0 ? 4 : 0);
    /* This kernel counts current out of the battery as positive, iDroid as negative */
    int current = -read_number(CURRENT, 0) / 1000, charge = read_number(CHARGE, -1);
    if (state != 2 && current > 0) current = -current;
    int32_t r[10] = {TAG('I', 'D', 'B', 'T'), clamp(percent, 0, 100), state, plugged, read_number(PRESENT, 1) != 0,
                     clamp(read_number(TEMP, 250), -2731, 2000), clamp(read_number(VOLTAGE, 0) / 1000, 0, 100000),
                     clamp(current, -100000, 100000), charge > 0 ? charge / 1000 : -1, clamp(read_number(CYCLES, -1), -1, 1000000)};
    /* The level and the charger straight away, the rest once a minute */
    if (battery_sent && !memcmp(r, battery_last, 16) && now - battery_sent < BATTERY_REFRESH_MS) return;
    if (send(battery, r, sizeof r, MSG_NOSIGNAL | MSG_DONTWAIT) != sizeof r) { drop_battery(); return; }
    if (!battery_sent) LOG("battery %d%%, status %d, plugged %d", r[1], r[2], r[3]);
    memcpy(battery_last, r, sizeof r);
    battery_sent = now;
}

static void battery_turn(const char *path, int64_t now) {
    if (battery < 0) {
        if (now - battery_try < RESEND_MS) return;
        battery_try = now;
        if ((battery = connect_to(path, 0)) < 0) return;
        battery_sent = 0;
    } else if (now - battery_try < BATTERY_CHECK_MS) return;
    battery_try = now;
    send_battery(now);
}

static int listen_for_touches(void) {
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = INPUT_SOCKET};
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    unlink(INPUT_SOCKET);
    if (fd < 0 || bind(fd, (struct sockaddr *)&a, sizeof a) || chmod(INPUT_SOCKET, 0600) || listen(fd, 1)) {
        LOG("cannot listen on " INPUT_SOCKET ": %s", strerror(errno));
        exit(1);
    }
    return fd;
}

int main(int argc, char **argv) {
    if (argc > 2 && !strcmp(argv[1], "--run")) {
        /* Started from the root bridge SIGCHLD is ignored, and iOS's launchd aborts when it can't collect its children */
        for (int i = 1; i < NSIG; i++) signal(i, SIG_DFL);
        umask(022);
        become_shell();
        execvp(argv[2], argv + 2);
        LOG("cannot run %s: %s", argv[2], strerror(errno));
        return 127;
    }
    if (argc < 2 || argv[1][0] == '-') { fprintf(stderr, "usage: %s PANEL_SOCKET [WIDTHxHEIGHT [BATTERY_SOCKET]] | --run PROGRAM [ARGS...]\n", argv[0]); return 2; }
    if (argc > 2 && (sscanf(argv[2], "%dx%d", &screen_w, &screen_h) != 2 || screen_w < 2 || screen_h < 2)) { LOG("bad screen size %s", argv[2]); return 2; }
    signal(SIGPIPE, SIG_IGN);
    listener = listen_for_touches();
    open_readings();
    become_shell();
    size_buffers(screen_w, screen_h);

    for (;;) {
        int64_t now = now_ms();
        if (panel < 0 && now - panel_try >= RESEND_MS) {
            panel_try = now;
            if ((panel = connect_to(argv[1], O_NONBLOCK)) >= 0) LOG("connected to iOS");
        }
        if (display < 0 && now - display_try >= RESEND_MS) {
            display_try = now;
            if ((display = connect_to(DISPLAY_SOCKET, 0)) >= 0) LOG("connected to the display bridge");
        }
        if (argc > 3) battery_turn(argv[3], now);
        if (inflight >= 0 && now - last_send > ACK_LIMIT_MS) drop_display();
        if (key_up_at && now >= key_up_at) side_button(false);
        present();

        struct pollfd p[5] = {{panel, POLLIN, 0}, {display, POLLIN, 0}, {listener, POLLIN, 0}, {toucher, POLLIN, 0}, {battery, POLLIN, 0}};
        if (poll(p, 5, key_up_at ? 20 : 250) <= 0) continue;
        if (p[4].revents) drop_battery(); /* ikernel never writes here, so this is the end of the link */
        if (p[3].revents) read_touches();
        if (p[2].revents & POLLIN) {
            int fd = accept4(listener, NULL, NULL, SOCK_CLOEXEC);
            if (fd >= 0) { drop_toucher(); toucher = fd; }
        }
        if (p[1].revents && display == p[1].fd) read_ack();
        if (p[0].revents && panel == p[0].fd) read_panel();
    }
}
