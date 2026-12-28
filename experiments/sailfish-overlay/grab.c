// Preloaded into the private phoc: takes the touchscreen exclusively, so the host distro's session gets no taps
#define _GNU_SOURCE
#include <dlfcn.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
struct libseat;
int libseat_open_device(struct libseat *s, const char *path, int *fd) {
    static int (*real)(struct libseat *, const char *, int *);
    if (!real) real = dlsym(RTLD_NEXT, "libseat_open_device");
    int id = real(s, path, fd); char name[64] = "";
    if (id >= 0 && !strncmp(path, "/dev/input/", 11) && ioctl(*fd, EVIOCGNAME(sizeof name), name) >= 0 && !strcmp(name, "kaos-touch"))
        fprintf(stderr, "GRAB: %s %s\n", path, ioctl(*fd, EVIOCGRAB, 1) ? "failed" : "ok");
    return id;
}
