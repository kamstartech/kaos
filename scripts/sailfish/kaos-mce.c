/* kaos-mce: answers for SailfishOS's mce, devicelock and dsme services beside Android.
 *
 * The real ones drive the screen, buttons, lights and power, which belong to
 * Android here. Lipstick only draws once mce says the display is on.
 *
 * gcc -O2 -Wall -o kaos-mce kaos-mce.c $(pkg-config --cflags dbus-1) -ldbus-1 -lpthread -lm
 */
#include <dbus/dbus.h>
#include <fcntl.h>
#include <grp.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define REQ "com.nokia.mce.request"
#define POWER "/sys/class/power_supply/battery/"

static DBusConnection *bus;
static int level = -1, charging = -1;

static void read_line(const char *path, char *out, int size) {
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (!f) return;
    if (!fgets(out, size, f)) out[0] = 0;
    out[strcspn(out, "\n")] = 0;
    fclose(f);
}

static const char *battery_status(void) { return level >= 100 ? "full" : level < 5 ? "empty" : level < 10 ? "low" : "ok"; }
static const char *battery_state(void) { return level >= 100 ? "full" : charging ? "charging" : "discharging"; }

static void send_signal(const char *name, int type, const void *value) {
    DBusMessage *m = dbus_message_new_signal("/com/nokia/mce/signal", "com.nokia.mce.signal", name);
    dbus_message_append_args(m, type, value, DBUS_TYPE_INVALID);
    dbus_connection_send(bus, m, NULL);
    dbus_message_unref(m);
}

static void check_battery(void) {
    char b[32];
    read_line(POWER "capacity", b, sizeof b);
    int l = b[0] ? atoi(b) : 50;
    read_line(POWER "status", b, sizeof b);
    int c = !strcmp(b, "Charging") || !strcmp(b, "Full");
    if (l != level) {
        level = l;
        const char *s = battery_status();
        send_signal("battery_level_ind", DBUS_TYPE_INT32, &level);
        send_signal("battery_status_ind", DBUS_TYPE_STRING, &s);
    }
    if (c != charging) {
        charging = c;
        const char *s = c ? "on" : "off", *t = battery_state(), *u = c ? "connected" : "disconnected";
        send_signal("charger_state_ind", DBUS_TYPE_STRING, &s);
        send_signal("battery_state_ind", DBUS_TYPE_STRING, &t);
        send_signal("usb_cable_state_ind", DBUS_TYPE_STRING, &u);
    }
}

/* Android owns the backlight: slider moves go to a listener in kaos-service, 1 to 100 */
#define BRIGHTNESS "/system/osso/dsm/display/display_brightness"
#define BRIGHTNESS_MAX "/system/osso/dsm/display/max_display_brightness_levels"
#define BACKLIGHT "/sys/class/backlight/panel0-backlight/"
static dbus_int32_t brightness = 50, wanted;
static time_t set_at;

static void put_int(DBusMessageIter *i, dbus_int32_t value) {
    DBusMessageIter v;
    dbus_message_iter_open_container(i, DBUS_TYPE_VARIANT, "i", &v);
    dbus_message_iter_append_basic(&v, DBUS_TYPE_INT32, &value);
    dbus_message_iter_close_container(i, &v);
}

static void check_brightness(void) {
    char b[32];
    if (wanted || time(NULL) - set_at < 3) return;
    read_line(BACKLIGHT "max_brightness", b, sizeof b);
    double max = atof(b);
    read_line(BACKLIGHT "brightness", b, sizeof b);
    /* 0 means the screen is off, not dark */
    if (max <= 0 || atof(b) <= 0) return;
    dbus_int32_t now = lround(100 * pow(atof(b) / max, 1 / 2.2));
    if (now < 1) now = 1;
    if (now == brightness) return;
    brightness = now;
    DBusMessage *m = dbus_message_new_signal("/com/nokia/mce/signal", "com.nokia.mce.signal", "config_change_ind");
    DBusMessageIter i;
    const char *key = BRIGHTNESS;
    dbus_message_iter_init_append(m, &i);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &key);
    put_int(&i, brightness);
    dbus_connection_send(bus, m, NULL);
    dbus_message_unref(m);
}

static void send_brightness(void) {
    char line[32];
    int fd = open("/dev/socket/kaos_brightness", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    int n = snprintf(line, sizeof line, "%.4f\n", pow(wanted / 100.0, 2.2));
    if (fd < 0 || write(fd, line, n) != n) perror("brightness");
    if (fd >= 0) close(fd);
    wanted = 0;
    set_at = time(NULL);
}

static DBusMessage *answer_config(DBusMessage *m, const char *name) {
    DBusMessage *r = dbus_message_new_method_return(m);
    DBusMessageIter in, out, v, d, e;
    const char *key = "", *keys[] = {BRIGHTNESS, BRIGHTNESS_MAX};
    dbus_message_iter_init_append(r, &out);
    if (!strcmp(name, "get_config_all")) {
        dbus_message_iter_open_container(&out, DBUS_TYPE_ARRAY, "{sv}", &d);
        for (int k = 0; k < 2; k++) {
            dbus_message_iter_open_container(&d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
            dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &keys[k]);
            put_int(&e, k ? 100 : brightness);
            dbus_message_iter_close_container(&d, &e);
        }
        dbus_message_iter_close_container(&out, &d);
        return r;
    }
    if (dbus_message_iter_init(m, &in) && (dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_STRING || dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_OBJECT_PATH))
        dbus_message_iter_get_basic(&in, &key);
    bool level_key = !strcmp(key, BRIGHTNESS);
    if (!strcmp(name, "get_config") && (level_key || !strcmp(key, BRIGHTNESS_MAX))) { put_int(&out, level_key ? brightness : 100); return r; }
    if (!strcmp(name, "set_config") && level_key && dbus_message_iter_next(&in) && dbus_message_iter_get_arg_type(&in) == DBUS_TYPE_VARIANT) {
        dbus_message_iter_recurse(&in, &v);
        if (dbus_message_iter_get_arg_type(&v) == DBUS_TYPE_INT32) {
            dbus_int32_t x;
            dbus_bool_t yes = TRUE;
            dbus_message_iter_get_basic(&v, &x);
            wanted = brightness = x < 1 ? 1 : x > 100 ? 100 : x;
            dbus_message_iter_append_basic(&out, DBUS_TYPE_BOOLEAN, &yes);
            return r;
        }
    }
    dbus_message_unref(r);
    return dbus_message_new_error(m, DBUS_ERROR_NOT_SUPPORTED, "not available beside Android");
}

static void call(const char *dest, const char *path, const char *iface, const char *method, dbus_bool_t arg) {
    DBusMessage *m = dbus_message_new_method_call(dest, path, iface, method);
    dbus_message_append_args(m, DBUS_TYPE_BOOLEAN, &arg, DBUS_TYPE_INVALID);
    dbus_message_set_no_reply(m, TRUE);
    dbus_message_set_auto_start(m, FALSE);
    dbus_connection_send(bus, m, NULL);
    dbus_message_unref(m);
}
static void let_lipstick_draw(void) { call("org.nemomobile.compositor", "/", "org.nemomobile.compositor", "setUpdatesEnabled", TRUE); }
static void open_lockscreen(void) { call("com.nokia.system_ui", "/com/nokia/system_ui/request", "com.nokia.system_ui.request", "tklock_close", FALSE); }

/* Fixed answers; the display is always on and unlocked because Android's own lock guards the phone */
static const struct { const char *method, *answer; } fixed[] = {
    {"get_display_status", "on"}, {"get_tklock_mode", "unlocked"}, {"get_touch_input_policy", "enabled"},
    {"get_keypad_input_policy", "enabled"}, {"get_display_blanking_policy", "default"}, {"get_charging_state", "enabled"},
    {"get_forced_charging", "disabled"}, {"get_memory_level", "normal"}, {"get_version", "kaos"},
    {"mouse_available_state_req", "unavailable"}, {"keyboard_available_state_req", "unavailable"}, {"key_state_req", "unavailable"},
};
static const char *no_args[] = {"get_inactivity_status", "get_psm_state", "get_charging_suspendable"};

static DBusMessage *answer_mce(DBusMessage *m, const char *name) {
    if (strstr(name, "et_config")) return answer_config(m, name);
    DBusMessage *r = dbus_message_new_method_return(m);
    const char *s = NULL;
    for (unsigned i = 0; i < sizeof fixed / sizeof *fixed; i++) if (!strcmp(name, fixed[i].method)) s = fixed[i].answer;
    if (!strcmp(name, "get_battery_status")) s = battery_status();
    if (!strcmp(name, "get_battery_state")) s = battery_state();
    if (!strcmp(name, "get_charger_state")) s = charging ? "on" : "off";
    if (!strcmp(name, "get_charger_type")) s = charging ? "usb" : "none";
    if (!strcmp(name, "get_usb_cable_state")) s = charging ? "connected" : "disconnected";
    if (s) { dbus_message_append_args(r, DBUS_TYPE_STRING, &s, DBUS_TYPE_INVALID); return r; }
    if (!strcmp(name, "get_battery_level")) { dbus_message_append_args(r, DBUS_TYPE_INT32, &level, DBUS_TYPE_INVALID); return r; }
    if (!strcmp(name, "get_call_state")) {
        const char *a = "none", *b = "normal";
        dbus_message_append_args(r, DBUS_TYPE_STRING, &a, DBUS_TYPE_STRING, &b, DBUS_TYPE_INVALID);
        return r;
    }
    if (!strcmp(name, "req_cpu_keepalive_period")) {
        dbus_int32_t seconds = 60;
        dbus_message_append_args(r, DBUS_TYPE_INT32, &seconds, DBUS_TYPE_INVALID);
        return r;
    }
    if (!strncmp(name, "req_cpu_keepalive_", 18)) {
        dbus_bool_t yes = TRUE;
        dbus_message_append_args(r, DBUS_TYPE_BOOLEAN, &yes, DBUS_TYPE_INVALID);
        return r;
    }
    dbus_bool_t no = FALSE;
    for (unsigned i = 0; i < sizeof no_args / sizeof *no_args; i++)
        if (!strcmp(name, no_args[i])) { dbus_message_append_args(r, DBUS_TYPE_BOOLEAN, &no, DBUS_TYPE_INVALID); return r; }
    if (!strncmp(name, "get_", 4)) { dbus_message_unref(r); return dbus_message_new_error(m, DBUS_ERROR_NOT_SUPPORTED, "not available beside Android"); }
    if (!strcmp(name, "req_tklock_mode_change")) open_lockscreen();
    return r;
}

static DBusHandlerResult handle(DBusConnection *c, DBusMessage *m, void *data) {
    (void)data;
    const char *iface = dbus_message_get_interface(m), *name = dbus_message_get_member(m), *path = dbus_message_get_path(m);
    if (dbus_message_is_signal(m, DBUS_INTERFACE_DBUS, "NameOwnerChanged")) {
        const char *who, *old, *new;
        if (dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &who, DBUS_TYPE_STRING, &old, DBUS_TYPE_STRING, &new, DBUS_TYPE_INVALID) && *new) {
            if (!strcmp(who, "org.nemomobile.compositor")) let_lipstick_draw();
            if (!strcmp(who, "com.nokia.system_ui")) open_lockscreen();
        }
        return DBUS_HANDLER_RESULT_HANDLED;
    }
    if (dbus_message_is_signal(m, "com.nokia.startup.signal", "init_done")) { let_lipstick_draw(); open_lockscreen(); return DBUS_HANDLER_RESULT_HANDLED; }
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL || !iface || !name || !path) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    DBusMessage *r = NULL;
    if (!strcmp(iface, REQ)) r = answer_mce(m, name);
    else if (!strcmp(path, "/devicelock") && !strcmp(name, "state")) {
        dbus_int32_t unlocked = 0;
        r = dbus_message_new_method_return(m);
        dbus_message_append_args(r, DBUS_TYPE_INT32, &unlocked, DBUS_TYPE_INVALID);
    } else if (!strcmp(iface, "com.nokia.dsme.request")) {
        r = dbus_message_new_method_return(m);
        if (!strcmp(name, "req_shutdown") || !strcmp(name, "req_reboot")) {
            printf("SailfishOS asked to %s: stopping it, Android keeps running\n", name + 4);
            fflush(stdout);
            if (system("systemctl --no-block poweroff") != 0) fprintf(stderr, "could not stop SailfishOS\n");
        } else if (!strcmp(name, "get_state")) { const char *s = "USER"; dbus_message_append_args(r, DBUS_TYPE_STRING, &s, DBUS_TYPE_INVALID); }
    }
    if (!r) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    if (!dbus_message_get_no_reply(m)) dbus_connection_send(c, r, NULL);
    dbus_message_unref(r);
    return DBUS_HANDLER_RESULT_HANDLED;
}

/* SailfishOS's screens read the lock state from this private socket, not the system bus */
#define LOCK_DIR "/run/nemo-devicelock"
static DBusWatch *watches[64];

static dbus_bool_t add_watch(DBusWatch *w, void *d) {
    (void)d;
    for (int i = 0; i < 64; i++) if (!watches[i]) { watches[i] = w; return TRUE; }
    return FALSE;
}
static void remove_watch(DBusWatch *w, void *d) { (void)d; for (int i = 0; i < 64; i++) if (watches[i] == w) watches[i] = NULL; }
static dbus_bool_t any_user(DBusConnection *c, unsigned long uid, void *d) { (void)c; (void)uid; (void)d; return TRUE; }

/* Only the lock state is answered; codes, encryption and device reset are refused */
static DBusHandlerResult lock_handle(DBusConnection *c, DBusMessage *m, void *d) {
    (void)d;
    if (dbus_message_is_signal(m, DBUS_INTERFACE_LOCAL, "Disconnected")) { dbus_connection_unref(c); return DBUS_HANDLER_RESULT_HANDLED; }
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    const char *iface = "", *key = "", *name = dbus_message_get_member(m);
    DBusMessage *r;
    if (dbus_message_is_method_call(m, DBUS_INTERFACE_PROPERTIES, "Get") &&
        dbus_message_get_args(m, NULL, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &key, DBUS_TYPE_INVALID) &&
        !strcmp(iface, "org.nemomobile.devicelock.DeviceLock") && !strcmp(key, "State")) {
        DBusMessageIter i, v;
        dbus_int32_t unlocked = 0;
        r = dbus_message_new_method_return(m);
        dbus_message_iter_init_append(r, &i);
        dbus_message_iter_open_container(&i, DBUS_TYPE_VARIANT, "i", &v);
        dbus_message_iter_append_basic(&v, DBUS_TYPE_INT32, &unlocked);
        dbus_message_iter_close_container(&i, &v);
    } else {
        printf("lock socket: refused %s %s %s.%s\n", dbus_message_get_path(m), name, iface, key);
        fflush(stdout);
        r = dbus_message_new_error(m, DBUS_ERROR_NOT_SUPPORTED, "not available beside Android");
    }
    if (!dbus_message_get_no_reply(m)) dbus_connection_send(c, r, NULL);
    dbus_message_unref(r);
    return DBUS_HANDLER_RESULT_HANDLED;
}

static DBusConnection *clients[64];
static void lock_client(DBusServer *s, DBusConnection *c, void *d) {
    (void)s; (void)d;
    for (int i = 0; i < 64; i++) {
        if (clients[i] && dbus_connection_get_is_connected(clients[i])) continue;
        if (clients[i]) dbus_connection_unref(clients[i]);
        clients[i] = dbus_connection_ref(c);
        dbus_connection_ref(c); /* released on "Disconnected" */
        dbus_connection_set_unix_user_function(c, any_user, NULL, NULL);
        dbus_connection_set_watch_functions(c, add_watch, remove_watch, NULL, NULL, NULL);
        dbus_connection_add_filter(c, lock_handle, NULL, NULL);
        return;
    }
}

static void *lock_socket(void *arg) {
    (void)arg;
    DBusError e;
    dbus_error_init(&e);
    mkdir(LOCK_DIR, 0755);
    unlink(LOCK_DIR "/socket");
    DBusServer *s = dbus_server_listen("unix:path=" LOCK_DIR "/socket", &e);
    if (!s) { fprintf(stderr, "lock socket: %s\n", e.message); return NULL; }
    struct group *g = getgrnam("privileged");
    if (!g || chown(LOCK_DIR "/socket", 0, g->gr_gid) || chmod(LOCK_DIR "/socket", 0660)) perror("lock socket permissions");
    dbus_server_set_new_connection_function(s, lock_client, NULL, NULL);
    dbus_server_set_watch_functions(s, add_watch, remove_watch, NULL, NULL, NULL);
    for (;;) {
        struct pollfd p[64];
        DBusWatch *w[64];
        int n = 0;
        for (int i = 0; i < 64; i++) {
            if (!watches[i] || !dbus_watch_get_enabled(watches[i])) continue;
            unsigned f = dbus_watch_get_flags(watches[i]);
            w[n] = watches[i];
            p[n++] = (struct pollfd){dbus_watch_get_unix_fd(watches[i]), (f & DBUS_WATCH_READABLE ? POLLIN : 0) | (f & DBUS_WATCH_WRITABLE ? POLLOUT : 0), 0};
        }
        poll(p, n, -1);
        for (int k = 0; k < n; k++) {
            unsigned f = (p[k].revents & POLLIN ? DBUS_WATCH_READABLE : 0) | (p[k].revents & POLLOUT ? DBUS_WATCH_WRITABLE : 0) |
                         (p[k].revents & POLLHUP ? DBUS_WATCH_HANGUP : 0) | (p[k].revents & POLLERR ? DBUS_WATCH_ERROR : 0);
            bool live = false;
            for (int i = 0; i < 64; i++) live |= watches[i] == w[k];
            if (f && live) dbus_watch_handle(w[k], f);
        }
        for (int i = 0; i < 64; i++)
            if (clients[i]) while (dbus_connection_dispatch(clients[i]) == DBUS_DISPATCH_DATA_REMAINS) {}
    }
}

int main(void) {
    pthread_t lock;
    dbus_threads_init_default();
    if (pthread_create(&lock, NULL, lock_socket, NULL)) return 1;
    DBusError e;
    dbus_error_init(&e);
    bus = dbus_bus_get(DBUS_BUS_SYSTEM, &e);
    if (!bus) { fprintf(stderr, "no system bus: %s\n", e.message); return 1; }
    dbus_connection_add_filter(bus, handle, NULL, NULL);
    const char *names[] = {"com.nokia.mce", "org.nemomobile.devicelock", "com.nokia.dsme"};
    for (int i = 0; i < 3; i++)
        if (dbus_bus_request_name(bus, names[i], DBUS_NAME_FLAG_DO_NOT_QUEUE, &e) != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
            fprintf(stderr, "cannot answer as %s: %s\n", names[i], dbus_error_is_set(&e) ? e.message : "already taken");
            dbus_error_free(&e);
            if (i == 0) return 1;
        }
    dbus_bus_add_match(bus, "type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',arg0='org.nemomobile.compositor'", NULL);
    dbus_bus_add_match(bus, "type='signal',sender='org.freedesktop.DBus',member='NameOwnerChanged',arg0='com.nokia.system_ui'", NULL);
    dbus_bus_add_match(bus, "type='signal',interface='com.nokia.startup.signal'", NULL);
    check_battery();
    let_lipstick_draw();
    check_brightness();
    time_t battery_at = time(NULL), brightness_at = battery_at;
    /* While the slider moves, the newest value goes out at most every 100 ms */
    while (dbus_connection_read_write_dispatch(bus, wanted ? 100 : 2000)) {
        static struct timespec sent;
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        if (wanted && (t.tv_sec - sent.tv_sec) * 1000 + (t.tv_nsec - sent.tv_nsec) / 1000000 >= 100) { sent = t; send_brightness(); }
        if (time(NULL) - brightness_at >= 2) { brightness_at = time(NULL); check_brightness(); }
        if (time(NULL) - battery_at >= 10) { battery_at = time(NULL); check_battery(); }
    }
    return 1;
}
