/* kaos-fixes: loaded into every Ubuntu Touch program beside Android. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <sys/syscall.h>

/* Kernels before the fork.c fix of 2026-12-29 refuse CLONE_PIDFD unless the result starts at zero.
 * Qt leaves it unset, then kills process -1, which is the user's whole session. */
long syscall(long nr, ...) {
    long a[6];
    va_list v;
    va_start(v, nr);
    for (int i = 0; i < 6; i++) a[i] = va_arg(v, long);
    va_end(v);
    if (nr == SYS_clone && (a[0] & 0x1000) && !(a[0] & 0x00100000) && a[2]) *(int *)a[2] = 0;
    register long x8 __asm__("x8") = nr, x0 __asm__("x0") = a[0], x1 __asm__("x1") = a[1], x2 __asm__("x2") = a[2];
    register long x3 __asm__("x3") = a[3], x4 __asm__("x4") = a[4], x5 __asm__("x5") = a[5];
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
    if (x0 < 0 && x0 > -4096) { errno = -x0; return -1; }
    return x0;
}

/* Ubuntu's accounts service sometimes never answers this call, which froze the whole screen.
 * Nothing uses the answer, so the call is sent without waiting for one. */
void act_user_set_language(void *user, const char *language) {
    void *gio = dlopen("libgio-2.0.so.0", RTLD_LAZY), *glib = dlopen("libglib-2.0.so.0", RTLD_LAZY), *act = dlopen("libaccountsservice.so.0", RTLD_LAZY);
    if (!gio || !glib || !act) return;
    const char *(*path)(void *) = dlsym(act, "act_user_get_object_path");
    void *(*bus_get)(int, void *, void *) = dlsym(gio, "g_bus_get_sync");
    void *(*variant)(const char *, ...) = dlsym(glib, "g_variant_new");
    void (*call)(void *, const char *, const char *, const char *, const char *, void *, void *, int, int, void *, void *, void *) = dlsym(gio, "g_dbus_connection_call");
    void *bus = path && bus_get && variant && call && language ? bus_get(1, NULL, NULL) : NULL;
    if (bus) call(bus, "org.freedesktop.Accounts", path(user), "org.freedesktop.Accounts.User", "SetLanguage", variant("(s)", language), NULL, 0, -1, NULL, NULL, NULL);
}
