/* kaos-notify: shows Android's notifications in SailfishOS.
 *
 * The Kaos app writes one line for each to /dev/socket/kaos_notify, only when the
 * user has turned on notification forwarding. Fields are base64, split by spaces:
 *   + key app title text     posted or changed
 *   - key                    removed
 *
 * gcc -O2 -Wall -o kaos-notify kaos-notify.c $(pkg-config --cflags dbus-1) -ldbus-1
 */
#include <dbus/dbus.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PIPE "/dev/socket/kaos_notify"
#define NAME "org.freedesktop.Notifications"
#define OWNER "kaos-android"
#ifndef ICON
#define ICON "icon-lock-information"
#endif

static DBusConnection *bus;
static struct { char key[256]; dbus_uint32_t id; } shown[128];
static int next;

static void decode(const char *in, char *out, size_t size) {
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t v = 0;
    size_t n = 0;
    int bits = 0;
    for (; *in && n + 1 < size; in++) {
        const char *p = strchr(abc, *in);
        if (!p) break;
        v = v << 6 | (p - abc);
        if ((bits += 6) >= 8) out[n++] = v >> (bits -= 8);
    }
    out[n] = 0;
    /* D-Bus drops the connection on broken text */
    if (!dbus_validate_utf8(out, NULL)) snprintf(out, size, "?");
}

static void hint(DBusMessageIter *d, const char *key, const char *value) {
    DBusMessageIter e, v;
    dbus_message_iter_open_container(d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "s", &v);
    dbus_message_iter_append_basic(&v, DBUS_TYPE_STRING, &value);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(d, &e);
}

static DBusMessage *ask(DBusMessage *m) {
    DBusError e;
    dbus_error_init(&e);
    DBusMessage *r = dbus_connection_send_with_reply_and_block(bus, m, 5000, &e);
    dbus_message_unref(m);
    if (!r) { fprintf(stderr, "%s\n", e.message); dbus_error_free(&e); }
    if (!dbus_connection_get_is_connected(bus)) exit(1);
    return r;
}

static void take_down(dbus_uint32_t id) {
    DBusMessage *m = dbus_message_new_method_call(NAME, "/org/freedesktop/Notifications", NAME, "CloseNotification");
    dbus_message_append_args(m, DBUS_TYPE_UINT32, &id, DBUS_TYPE_INVALID);
    DBusMessage *r = ask(m);
    if (r) dbus_message_unref(r);
}

/* SailfishOS saves notifications, so ones from an earlier session may be out of date */
static void clear_old(void) {
    const char *owner = OWNER;
    DBusMessage *m = dbus_message_new_method_call(NAME, "/org/freedesktop/Notifications", NAME, "GetNotifications");
    dbus_message_append_args(m, DBUS_TYPE_STRING, &owner, DBUS_TYPE_INVALID);
    DBusMessage *r = ask(m);
    DBusMessageIter i, l, s;
    if (!r) return;
    if (dbus_message_iter_init(r, &i) && dbus_message_iter_get_arg_type(&i) == DBUS_TYPE_ARRAY)
        for (dbus_message_iter_recurse(&i, &l); dbus_message_iter_get_arg_type(&l) == DBUS_TYPE_STRUCT; dbus_message_iter_next(&l)) {
            dbus_uint32_t id;
            dbus_message_iter_recurse(&l, &s);
            if (!dbus_message_iter_next(&s) || dbus_message_iter_get_arg_type(&s) != DBUS_TYPE_UINT32) continue;
            dbus_message_iter_get_basic(&s, &id);
            take_down(id);
        }
    dbus_message_unref(r);
}

static void show(int slot, const char *app, const char *title, const char *text) {
    DBusMessage *m = dbus_message_new_method_call(NAME, "/org/freedesktop/Notifications", NAME, "Notify");
    DBusMessageIter i, a;
    const char *icon = ICON;
    dbus_int32_t expire = -1;
    dbus_message_iter_init_append(m, &i);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &app);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_UINT32, &shown[slot].id);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &icon);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &title);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &text);
    dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "s", &a);
    dbus_message_iter_close_container(&i, &a);
    dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &a);
    hint(&a, "x-nemo-owner", OWNER);
    hint(&a, "x-nemo-preview-summary", title);
    hint(&a, "x-nemo-preview-body", text);
    dbus_message_iter_close_container(&i, &a);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_INT32, &expire);
    DBusMessage *r = ask(m);
    if (!r) return;
    dbus_message_get_args(r, NULL, DBUS_TYPE_UINT32, &shown[slot].id, DBUS_TYPE_INVALID);
    dbus_message_unref(r);
}

static void handle(char *line) {
    char *f[5] = {0}, key[256], app[256], title[1024], text[4096];
    int n = 0;
    line[strcspn(line, "\n")] = 0;
    for (char *p; n < 5 && (p = strsep(&line, " "));) f[n++] = p;
    if (n < 2 || !*f[1]) return;
    decode(f[1], key, sizeof key);
    int slot = -1;
    for (int i = 0; i < 128; i++) if (shown[i].id && !strcmp(shown[i].key, key)) slot = i;
    if (*f[0] == '-' && slot >= 0) { take_down(shown[slot].id); shown[slot].id = 0; }
    if (*f[0] != '+' || n < 5) return;
    if (slot < 0) { slot = next++ % 128; shown[slot].id = 0; snprintf(shown[slot].key, sizeof shown[slot].key, "%s", key); }
    decode(f[2], app, sizeof app); decode(f[3], title, sizeof title); decode(f[4], text, sizeof text);
    show(slot, app, title, text);
}

int main(void) {
    DBusError e;
    static char line[8192];
    dbus_error_init(&e);
    bus = dbus_bus_get(DBUS_BUS_SESSION, &e);
    if (!bus) { fprintf(stderr, "no session bus: %s\n", e.message); return 1; }
    clear_old();
    for (;;) {
        /* Waits here until the app opens the other end */
        FILE *f = fopen(PIPE, "r");
        if (!f) { perror(PIPE); return 1; }
        while (fgets(line, sizeof line, f)) handle(line);
        fclose(f);
    }
}
