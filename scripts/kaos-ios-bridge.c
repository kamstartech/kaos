/* kaos-ios-bridge: joins iDroid's screen link to the Kaos app's display.
 *
 *   kaos-ios-bridge PANEL_SOCKET [WIDTHxHEIGHT [BATTERY_SOCKET [SOUND_SOCKET [VIBRATION_SOCKET]]]]
 *                                                 pictures, sound and vibration one way, touches and the battery level the other
 *   KAOS_IOS_DIRECT=1 (iOS without Android's Java side) adds the buttons, the panel, brightness and volume
 *   kaos-ios-bridge --run PROGRAM [ARGS...]       runs a program as Android's shell user
 *
 * iDroid side: 16-byte headers from ikernel ('IDFB' width height number, then RGBA; 'IDPW' on _ brightness)
 * and 20-byte records to it ('IDTC' finger phase x y; 'IDKY' page usage down).
 * Battery: 40-byte 'IDBT' records on ikernel's battery socket, see send_battery().
 * Sound: a 16-byte 'IDAU' header (rate, channels, bits), then samples; passed on to kaos-audio-bridge.cpp.
 * Microphone: KAOS_IOS_MIC names iOS's folder; iOS writes to mic-demand.fifo while it listens and reads stereo 16-bit from mic-pcm.fifo.
 * Vibration: ikernel connects to our socket and sends the motor's waveform, 48 kHz mono 16-bit.
 * Kaos side: KFR1 frames to kaos_ui.sock and int32[4] touches on kaos_input.sock, both from
 * kaos-display-bridge.cpp. ikernel only accepts its own user, so this runs as shell too.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <sys/un.h>
#include <time.h>
#include <sys/ioctl.h>
#include <linux/input.h>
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
#define SHORT_PRESS_MS 1000   /* longer is on its way to --power-held */
#ifndef SCREEN_SOCKET
#define SCREEN_SOCKET "/dev/socket/kaos_display_ctl.sock"
#endif
#define SCREEN_ON 0x03
#define SCREEN_OFF 0x04
#define SCREEN_LEVEL 0x05     /* and 16 bits: 0 dark, 65535 full */
#define BUTTON_DEVICES 4
#ifndef SHORTEST_LOCK_S
#define SHORTEST_LOCK_S 30    /* the least iOS offers */
#endif
#ifndef SLEEP_DIR
#define SLEEP_DIR "/sys/power/"
#define WAKE_CLOCK CLOCK_BOOTTIME_ALARM /* rings while the phone sleeps */
#define SLEEP_AFTER_MS 60000
#define SLEEP_S 300           /* then iOS gets AWAKE_S to fetch what is new */
#define AWAKE_S 30
#define AWAKE_EVENT_S 10      /* the same after Wi-Fi traffic or a button; a lit screen or sound keeps it awake longer */
#endif
#define WAKE_LOCK "kaos-ios"  /* the name that the kaos-ios script uses */
#define QUIET 30              /* out of 32767: less is silence */
#define FINGERS 10 /* the display bridge numbers fingers 0 to 9, and its wake-up tap 10 */
#define BLACK 3
#define BATTERY_CHECK_MS 5000
#define BATTERY_REFRESH_MS 60000
#ifndef SOUND_PIPE
#define SOUND_PIPE "/dev/socket/kaos_audio_out"
#endif
#ifndef MIC_PIPE
#define MIC_PIPE "/dev/socket/kaos_audio_mic"
#endif
#define MIC_FRAMES 1024      /* 4096 bytes in stereo, so iOS's pipe never holds half a frame */
#define MIC_PIPE_BYTES 16384 /* 85 ms: the most the sound can lag */
#define MIC_LEAD_FRAMES 960  /* 20 ms of silence first, to even out the flow */
#define MIC_QUIET_MS 300     /* iOS asks every few ms while it listens */
#define SOUND_FRAMES 1024 /* 4096 bytes: the most a pipe takes whole or not at all */
#ifndef MOTOR_DIR
#define MOTOR_DIR "/sys/class/leds/vibrator/"
#endif
#define BLOCK 240 /* 5 ms of the motor's waveform */
#define BLOCK_ON 2000 /* out of 32767 */
#define BLOCK_OFF 1000
#define BUZZ_BLOCKS 10 /* longer than this isn't a tap */
#define BUZZ_MS 1000
#define VIBRATION_GAP_MS 100
#ifndef INPUT_DIR
#define INPUT_DIR "/dev/input/"
#endif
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

/* --- Started from the start menu: the phone's power button and panel, which Android's Java side normally handles --- */
static int buttons[BUTTON_DEVICES] = {-1, -1, -1, -1};
static bool direct;
static bool lit = true;          /* what the panel was last told */
static uint32_t slider, slider_told; /* iOS's brightness: 1 to 65537, 0 when it has not said */
static _Atomic float volume = 1;
static _Atomic int64_t last_sound;
static int64_t last_used;        /* touch, button or the screen coming on */

static void read_buttons(int i) {
    static int64_t pressed;
    struct input_event e;
    ssize_t n;
    while ((n = read(buttons[i], &e, sizeof e)) == sizeof e) {
        if (e.type != EV_KEY || e.value > 1) continue;
        last_used = now_ms();
        if (e.code == KEY_VOLUMEUP || e.code == KEY_VOLUMEDOWN)
            tell_ios((uint32_t[5]){TAG('I', 'D', 'K', 'Y'), 0x0C, e.code == KEY_VOLUMEUP ? 0xE9 : 0xEA, e.value, 0});
        if (e.code != KEY_POWER) continue;
        bool tap = false;
        if (e.value) { pressed = panel_on ? now_ms() : 0; tap = !panel_on; }
        else if (pressed) { tap = now_ms() - pressed < SHORT_PRESS_MS; pressed = 0; }
        if (tap && !key_up_at) side_button(true);
    }
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) { LOG("buttons %d gone", i); close(buttons[i]); buttons[i] = -1; }
}

static bool tell_panel(const uint8_t *command, size_t size) {
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = SCREEN_SOCKET};
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    bool ok = fd >= 0 && sendto(fd, command, size, 0, (struct sockaddr *)&a, sizeof a) == (ssize_t)size;
    if (fd >= 0) close(fd);
    return ok;
}

static void light_panel(void) {
    if (slider != slider_told) {
        /* The eye sees half the light as much more than half, so the slider is squared */
        uint64_t s = slider - 1;
        uint32_t level = s >= 65536 ? 65535 : s * s / 65536;
        if (tell_panel((uint8_t[3]){SCREEN_LEVEL, level & 255, level >> 8}, 3)) slider_told = slider;
    }
    if (lit != panel_on && tell_panel((uint8_t[1]){panel_on ? SCREEN_ON : SCREEN_OFF}, 1)) lit = panel_on;
}

/* --- Auto-Lock: iOS's own idle timer never ends here, so this presses its side button --- */
static const char *after(const char *text, const char *what) {
    const char *at = text ? strstr(text, what) : NULL;
    return at ? at + strlen(what) : NULL;
}

/* Settings > Display & Brightness > Auto-Lock in seconds, 0 for never, -1 when the file does not say */
static int64_t auto_lock_seconds(const char *path) {
    static char text[256 * 1024];
    int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    ssize_t size = fd >= 0 ? read(fd, text, sizeof text - 1) : -1;
    if (fd >= 0) close(fd);
    text[size > 0 ? size : 0] = 0;
    const char *lock = after(after(text, "<key>restrictedValue</key>"), "<key>maxInactivity</key>");
    const char *end = lock ? strstr(lock, "</dict>") : NULL, *value = after(lock, "<key>value</key>");
    if (!end || !value || value > end) return -1;
    value += strspn(value, " \t\r\n");
    if (strncmp(value, "<integer>", 9) && strncmp(value, "<real>", 6)) return -1;
    double seconds = strtod(strchr(value, '>') + 1, NULL);
    return seconds >= SHORTEST_LOCK_S && seconds < INT32_MAX ? (int64_t)seconds : 0;
}

/* Sound counts as use, or a film would go dark; iOS does not tell us that an app wants the screen on */
static void lock_when_idle(const char *path, int64_t now) {
    static int64_t asked;
    static bool was_on, told;
    bool touching = false;
    for (int i = 0; i < FINGERS; i++) touching |= finger_down[i];
    if (touching || (panel_on && !was_on)) last_used = now;
    was_on = panel_on;
    int64_t sound = last_sound, idle = now - (sound > last_used ? sound : last_used);
    if (!panel_on || panel < 0 || latest < 0 || key_up_at || idle < SHORTEST_LOCK_S * 1000 || now - asked < 1000) return;
    asked = now;
    int64_t limit = auto_lock_seconds(path);
    if (limit < 0 && !told) { LOG("cannot read iOS's Auto-Lock setting"); told = true; }
    if (limit <= 0 || idle < limit * 1000) return;
    LOG("not used for %lld s: locking", (long long)limit);
    last_used = now;
    side_button(true);
}

/* --- Sleep: with the screen off and nothing playing, iOS stands still most of the time --- */
static _Atomic bool *may_sleep;  /* shared with the process that puts the phone to sleep */

static void update_may_sleep(int64_t now) {
    static int64_t off_since;
    if (panel_on || lit || key_up_at || panel < 0) off_since = now;
    int64_t quiet_since = last_sound > last_used ? last_sound : last_used;
    if (off_since > quiet_since) quiet_since = off_since;
    *may_sleep = now - quiet_since >= SLEEP_AFTER_MS;
}

static bool write_text(const char *path, const char *text) {
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    bool ok = fd >= 0 && write(fd, text, strlen(text)) == (ssize_t)strlen(text);
    if (fd >= 0) close(fd);
    return ok;
}

static bool says_one(const char *path) {
    char c = 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd >= 0) { if (read(fd, &c, 1) != 1) c = 0; close(fd); }
    return c == '1';
}

/* The USB port refuses to sleep with a cable in it */
static bool plugged_in(void) { return says_one(POWER_DIR "usb/present") || says_one(POWER_DIR "wireless/online"); }

static int64_t slept_ms(void) {
    struct timespec all, awake;
    clock_gettime(CLOCK_BOOTTIME, &all);
    clock_gettime(CLOCK_MONOTONIC, &awake);
    return (all.tv_sec - awake.tv_sec) * 1000LL + (all.tv_nsec - awake.tv_nsec) / 1000000;
}

/* Stays root, which the wake lock and the alarm need */
static void sleep_process(pid_t parent) {
    int count = open(SLEEP_DIR "wakeup_count", O_RDWR | O_CLOEXEC), alarm = timerfd_create(WAKE_CLOCK, TFD_NONBLOCK | TFD_CLOEXEC);
    bool refused = false;
    if (count < 0 || alarm < 0) { LOG("the phone can't sleep: %s", strerror(errno)); _exit(1); }
    while (getppid() == parent) {
        usleep(500000);
        if (!*may_sleep || plugged_in()) continue;
        char events[32];
        uint64_t rang = 0;
        int64_t before = slept_ms();
        write_text(SLEEP_DIR "wake_unlock", WAKE_LOCK);
        ssize_t n = pread(count, events, sizeof events, 0); /* waits while something else needs the phone awake */
        bool set = !timerfd_settime(alarm, 0, &(struct itimerspec){.it_value.tv_sec = SLEEP_S}, NULL);
        /* The kernel refuses if anything happened since that read */
        bool wanted = set && *may_sleep && !plugged_in(), slept = wanted && n > 0 && pwrite(count, events, n, 0) == n && write_text(SLEEP_DIR "state", "mem");
        write_text(SLEEP_DIR "wake_lock", WAKE_LOCK);
        if (read(alarm, &rang, sizeof rang) < 0) rang = 0;
        timerfd_settime(alarm, 0, &(struct itimerspec){0}, NULL);
        if (slept) LOG("slept %lld s, woken by %s", (long long)(slept_ms() - before) / 1000, rang ? "the alarm" : "the phone");
        else if (wanted && !refused) LOG("the phone did not go to sleep, trying again");
        refused = wanted && !slept;
        sleep(slept ? rang ? AWAKE_S : AWAKE_EVENT_S : wanted ? 5 : 0);
    }
    _exit(0);
}

static void start_sleep_process(void) {
    pid_t parent = getpid();
    may_sleep = mmap(NULL, sizeof *may_sleep, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (may_sleep == MAP_FAILED) { may_sleep = NULL; return; }
    if (fork() == 0) sleep_process(parent);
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
    last_used = now_ms();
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
        if (h[3]) slider = h[3];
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

/* --- Sound from iOS to kaos-audio-bridge --- */
static void play_sound(int fd, uint32_t bits) {
    static uint8_t in[SOUND_FRAMES * 8];
    int16_t out[SOUND_FRAMES * 2];
    size_t have = 0, frame = bits / 4, limit = SOUND_FRAMES * frame;
    int pipe_fd = -1;
    for (;;) {
        ssize_t n = recv(fd, in + have, limit - have, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        have += n;
        size_t samples = have / frame * 2;
        if (!samples) continue;
        if (bits == 16) memcpy(out, in, samples * 2);
        else for (size_t i = 0; i < samples; i++) {
            float f;
            memcpy(&f, in + i * 4, 4);
            out[i] = f >= 1 ? 32767 : f <= -1 ? -32767 : f == f ? (int16_t)(f * 32767) : 0;
        }
        float gain = volume;
        for (size_t i = 0; i < samples; i++) if (abs(out[i]) > QUIET) { last_sound = now_ms(); break; }
        if (gain < 1) for (size_t i = 0; i < samples; i++) out[i] = (int16_t)(out[i] * gain);
        size_t used = samples / 2 * frame;
        memmove(in, in + used, have - used);
        have -= used;
        if (pipe_fd < 0) pipe_fd = open(SOUND_PIPE, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
        struct pollfd p = {pipe_fd, POLLOUT, 0};
        if (pipe_fd < 0 || poll(&p, 1, 100) == 0) continue; /* nobody plays it: drop it, iOS must not wait */
        if (write(pipe_fd, out, samples * 2) < 0 && errno != EAGAIN) { close(pipe_fd); pipe_fd = -1; }
    }
    if (pipe_fd >= 0) close(pipe_fd);
}

static void *sound_thread(void *path) {
    for (;;) {
        uint32_t h[4];
        int fd = connect_to(path, 0);
        if (fd >= 0 && recv(fd, h, sizeof h, MSG_WAITALL) == (ssize_t)sizeof h) {
            bool known = h[0] == TAG('I', 'D', 'A', 'U') && h[1] == 48000 && h[2] == 2 && (h[3] == 16 || h[3] == 32);
            LOG("sound is %u Hz, %u channels, %u bits%s", h[1], h[2], h[3], known ? "" : ": can't play that");
            if (known) play_sound(fd, h[3]);
            LOG("sound link closed");
        }
        if (fd >= 0) close(fd);
        usleep(RESEND_MS * 1000);
    }
    return NULL;
}

/* --- Android's microphone to iOS, only while iOS listens --- */
static int open_mic_pipe(const char *dir, const char *name) {
    char path[256];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    int fd = open(path, O_RDWR | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) LOG("cannot open %s: %s", path, strerror(errno));
    return fd;
}

static bool empty_pipe(int fd) {
    char old[4096];
    bool any = false;
    while (read(fd, old, sizeof old) > 0) any = true;
    return any;
}

static void *mic_thread(void *dir) {
    int asked = open_mic_pipe(dir, "mic-demand.fifo"), to_ios = open_mic_pipe(dir, "mic-pcm.fifo");
    if (asked < 0 || to_ios < 0) return NULL;
    fcntl(to_ios, F_SETPIPE_SZ, MIC_PIPE_BYTES);
    for (;;) {
        struct pollfd p[2] = {{asked, POLLIN, 0}, {-1, POLLIN, 0}};
        if (poll(p, 1, -1) <= 0 || !empty_pipe(asked)) continue;
        int mic = open(MIC_PIPE, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (mic < 0) { LOG("no microphone: %s", strerror(errno)); sleep(1); continue; }
        LOG("iOS is listening");
        /* What is left from last time must not be heard; emptying it also makes kaos-audio-bridge open the microphone */
        empty_pipe(mic);
        empty_pipe(to_ios);
        int16_t mono[MIC_FRAMES], stereo[MIC_FRAMES * 2] = {0};
        write(to_ios, stereo, MIC_LEAD_FRAMES * 4);
        p[1].fd = mic;
        for (int64_t last = now_ms(); now_ms() - last <= MIC_QUIET_MS;) {
            poll(p, 2, 50);
            if (empty_pipe(asked)) last = now_ms();
            ssize_t n;
            while ((n = read(mic, mono, sizeof mono)) > 1) {
                for (int i = 0; i < n / 2; i++) stereo[i * 2] = stereo[i * 2 + 1] = mono[i];
                write(to_ios, stereo, n / 2 * 4); /* full: iOS is behind, so drop it */
            }
            if (p[1].revents & POLLHUP) { sleep(1); break; } /* kaos-audio-bridge is gone */
        }
        close(mic);
        LOG("iOS stopped listening");
    }
}

/* iOS leaves its volume to us: 'IDVL' or 'IDVR' (the last one again) and a level from 0 to 1 */
static void *volume_thread(void *path) {
    for (;;) {
        struct { uint32_t tag; float level; } r;
        int fd = connect_to(path, 0);
        while (fd >= 0 && recv(fd, &r, sizeof r, MSG_WAITALL) == (ssize_t)sizeof r)
            if ((r.tag == TAG('I', 'D', 'V', 'L') || r.tag == TAG('I', 'D', 'V', 'R')) && r.level >= 0 && r.level <= 1) volume = r.level * r.level;
        if (fd >= 0) close(fd);
        usleep(RESEND_MS * 1000);
    }
    return NULL;
}

/* --- Vibration from iOS to the phone's motor --- */
static int motor_time = -1, motor_start = -1;

/* Opened as root: the nodes belong to Android's system user */
static void open_motor(void) {
    motor_time = open(MOTOR_DIR "duration", O_WRONLY | O_CLOEXEC);
    motor_start = open(MOTOR_DIR "activate", O_WRONLY | O_CLOEXEC);
}

/* The motor's driver plays 20 ms or less as a crisp tap and more as a buzz; 0 stops it */
static void motor(int ms) {
    char text[16];
    int n = snprintf(text, sizeof text, "%d", ms);
    if (ms && pwrite(motor_time, text, n, 0) != n) return;
    if (pwrite(motor_start, ms ? "1" : "0", 1, 0) != 1) return;
}

static struct { int blocks, quiet, peak; int64_t buzz_until; } shake;

static void tap(void) { motor(shake.peak > 20000 ? 20 : shake.peak > 9000 ? 15 : 10); }

static void end_shake(void) {
    if (shake.buzz_until) motor(0);
    else if (shake.blocks == 1) tap();
    memset(&shake, 0, sizeof shake);
}

/* One 5 ms block: a burst starts as a tap, and becomes a buzz if it goes on */
static void feel_block(int peak, int64_t now) {
    if (!shake.blocks && peak < BLOCK_ON) return;
    if (peak < BLOCK_OFF) { if (++shake.quiet > (shake.buzz_until ? 3 : 0)) end_shake(); return; }
    shake.quiet = 0;
    shake.blocks++;
    if (peak > shake.peak) shake.peak = peak;
    if (shake.blocks == 2) tap(); /* the first block may hold only the start of it */
    if (shake.blocks > BUZZ_BLOCKS && now >= shake.buzz_until) { motor(BUZZ_MS); shake.buzz_until = now + BUZZ_MS * 4 / 5; }
}

static void *vibration_thread(void *arg) {
    int listen_fd = (int)(intptr_t)arg, peak = 0, count = 0;
    bool told = false;
    for (;;) {
        int fd = accept4(listen_fd, NULL, NULL, SOCK_CLOEXEC);
        if (fd < 0) { usleep(RESEND_MS * 1000); continue; }
        if (!told) LOG("vibration link open"); /* iOS opens it again for every few taps */
        told = true;
        for (;;) {
            int16_t s[4096];
            struct pollfd p = {fd, POLLIN, 0};
            if (poll(&p, 1, shake.blocks ? VIBRATION_GAP_MS : -1) == 0) { end_shake(); peak = count = 0; continue; }
            ssize_t n = recv(fd, s, sizeof s, 0);
            if (n <= 0) break;
            for (int i = 0; i < n / 2; i++) {
                int v = abs(s[i]);
                if (v > peak) peak = v;
                if (++count == BLOCK) { feel_block(peak, now_ms()); peak = count = 0; }
            }
        }
        end_shake();
        peak = count = 0;
        close(fd);
    }
    return NULL;
}

static int listen_for_vibration(const char *path) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    unlink(path);
    if (fd >= 0 && !bind(fd, (struct sockaddr *)&a, sizeof a) && !chmod(path, 0600) && !listen(fd, 2)) return fd;
    LOG("no vibration, cannot listen on %s: %s", path, strerror(errno));
    if (fd >= 0) close(fd);
    return -1;
}

static void start_thread(void *(*run)(void *), void *arg) {
    pthread_t t;
    if (pthread_create(&t, NULL, run, arg)) LOG("cannot start a thread");
    else pthread_detach(t);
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

static bool power_held(int fd, int hold_ms) {
    int64_t down = 0;
    for (;;) {
        int left = down ? (int)(down + hold_ms - now_ms()) : -1;
        if (down && left <= 0) return true;
        struct pollfd p = {fd, POLLIN, 0};
        int n = poll(&p, 1, left);
        if (n == 0 || (n < 0 && errno == EINTR)) continue;
        struct input_event e;
        if (n < 0 || read(fd, &e, sizeof e) != sizeof e) return false;
        if (e.type == EV_KEY && e.code == KEY_POWER) down = e.value ? (down ? down : now_ms()) : 0;
    }
}

static bool has_key(const uint8_t *keys, int key) { return keys[key / 8] >> (key % 8) & 1; }

/* The next device from *i on with a power button, or with volume = true also one with only volume keys */
static int open_buttons(int *i, bool volume_too, int flags) {
    int fd = -1;
    for (; *i < 32 && fd < 0; ++*i) {
        char path[32];
        uint8_t keys[KEY_MAX / 8 + 1] = {0};
        snprintf(path, sizeof path, INPUT_DIR "event%d", *i);
        if ((fd = open(path, O_RDONLY | O_CLOEXEC | flags)) < 0) continue;
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) < 0 || !(has_key(keys, KEY_POWER) || (volume_too && (has_key(keys, KEY_VOLUMEUP) || has_key(keys, KEY_VOLUMEDOWN))))) { close(fd); fd = -1; }
    }
    return fd;
}

/* Returns once the power button was held this long */
static int wait_power_held(int hold_ms) {
    int i = 0, fd = open_buttons(&i, false, 0);
    if (fd < 0) { LOG("no power button found"); return 1; }
    return power_held(fd, hold_ms) ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "--power-held")) return wait_power_held(atoi(argv[2]));
    if (argc > 2 && !strcmp(argv[1], "--run")) {
        /* Started from the root bridge SIGCHLD is ignored, and iOS's launchd aborts when it can't collect its children */
        for (int i = 1; i < NSIG; i++) signal(i, SIG_DFL);
        umask(022);
        become_shell();
        execvp(argv[2], argv + 2);
        LOG("cannot run %s: %s", argv[2], strerror(errno));
        return 127;
    }
    if (argc < 2 || argv[1][0] == '-') { fprintf(stderr, "usage: %s PANEL_SOCKET [WIDTHxHEIGHT [BATTERY_SOCKET [SOUND_SOCKET [VIBRATION_SOCKET]]]] | --power-held MS | --run PROGRAM [ARGS...]\n", argv[0]); return 2; }
    if (argc > 2 && (sscanf(argv[2], "%dx%d", &screen_w, &screen_h) != 2 || screen_w < 2 || screen_h < 2)) { LOG("bad screen size %s", argv[2]); return 2; }
    signal(SIGPIPE, SIG_IGN);
    listener = listen_for_touches();
    open_readings();
    open_motor();
    direct = getenv("KAOS_IOS_DIRECT") != NULL;
    const char *auto_lock = getenv("KAOS_IOS_SETTINGS");
    for (int n = 0, i = 0; direct && n < BUTTON_DEVICES && (buttons[n] = open_buttons(&i, true, O_NONBLOCK)) >= 0; n++) {}
    if (direct) start_sleep_process();
    become_shell();
    size_buffers(screen_w, screen_h);
    if (argc > 4) start_thread(sound_thread, argv[4]);
    if (getenv("KAOS_IOS_MIC")) start_thread(mic_thread, getenv("KAOS_IOS_MIC"));
    if (direct && getenv("KAOS_IOS_VOLUME")) start_thread(volume_thread, getenv("KAOS_IOS_VOLUME"));
    if (argc > 5) {
        int fd = motor_time >= 0 && motor_start >= 0 ? listen_for_vibration(argv[5]) : -1;
        if (fd >= 0) start_thread(vibration_thread, (void *)(intptr_t)fd);
        else LOG("this phone's motor can't be used");
    }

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
        if (direct) light_panel();
        if (direct && auto_lock) lock_when_idle(auto_lock, now);
        if (may_sleep) update_may_sleep(now);

        struct pollfd p[5 + BUTTON_DEVICES] = {{panel, POLLIN, 0}, {display, POLLIN, 0}, {listener, POLLIN, 0}, {toucher, POLLIN, 0}, {battery, POLLIN, 0}};
        for (int i = 0; i < BUTTON_DEVICES; i++) p[5 + i] = (struct pollfd){buttons[i], POLLIN, 0};
        if (poll(p, 5 + BUTTON_DEVICES, key_up_at ? 20 : 250) <= 0) continue;
        for (int i = 0; i < BUTTON_DEVICES; i++) if (p[5 + i].revents) read_buttons(i);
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
