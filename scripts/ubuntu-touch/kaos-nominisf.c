/* kaos-nominisf: preloaded into Ubuntu Touch's compositor beside Android.
 * Mir starts its own small SurfaceFlinger if it finds libminisf.so. Android's real one is running, so hide the file. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <string.h>

void *android_dlopen(const char *name, int flags) {
    static void *(*real)(const char *, int);
    if (name && strstr(name, "libminisf.so")) return NULL;
    if (!real) real = dlsym(RTLD_NEXT, "android_dlopen");
    return real ? real(name, flags) : NULL;
}
