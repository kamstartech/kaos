/*
 * kaos-rootd: gives a root shell to the Kaos app, adb and Android's own root programs, and refuses everyone else.
 * The kernel says who is connecting (SO_PEERCRED), so a caller can't pretend to be another app.
 * Usage: kaos-rootd [socket path]
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <android/log.h>

#define LOG(prio, ...) __android_log_print(ANDROID_LOG_##prio, "kaos-rootd", __VA_ARGS__)
#define SOCKET_PATH "/dev/kaos/root.sock"
#define APP "com.kaos.phosh"
#define UID_SHELL 2000

/* The app's user number. It must be our own build: signed with the ROM's key and part of the system. */
static int app_uid(void) {
    char line[1024], name[256], seinfo[256];
    int uid, found = -1;
    FILE *f = fopen("/data/system/packages.list", "re");
    if (!f) return -1;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%255s %d %*s %*s %255s", name, &uid, seinfo) != 3 || strcmp(name, APP)) continue;
        if (!strncmp(seinfo, "platform:privapp:", 17)) found = uid;
        break;
    }
    fclose(f);
    return found;
}

/* Distros share the network and some folders with Android, and use the same user numbers, but have their own process list. */
static int in_android(pid_t pid) {
    char path[64];
    struct stat own, peer;
    snprintf(path, sizeof path, "/proc/%d/ns/pid", pid);
    return !stat("/proc/self/ns/pid", &own) && !stat(path, &peer) && own.st_ino == peer.st_ino && own.st_dev == peer.st_dev;
}

static int allowed(const struct ucred *c) {
    if (c->pid <= 0 || !in_android(c->pid)) return 0;
    return c->uid == 0 || c->uid == UID_SHELL || (c->uid >= 10000 && (int)c->uid == app_uid());
}

static void serve(int fd) {
    struct ucred c;
    socklen_t len = sizeof c;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &c, &len) || !allowed(&c)) {
        LOG(WARN, "refused uid %d pid %d", (int)c.uid, (int)c.pid);
        _exit(1);
    }
    /* The security label the old nc-based service gave its shells */
    int label = open("/proc/self/attr/exec", O_WRONLY | O_CLOEXEC);
    if (label < 0 || write(label, "u:r:toolbox:s0", 14) != 14) LOG(WARN, "can't set the shell's label: %s", strerror(errno));
    if (label >= 0) close(label);
    int null = open("/dev/null", O_WRONLY | O_CLOEXEC);
    if (null < 0 || dup2(fd, 0) < 0 || dup2(fd, 1) < 0 || dup2(null, 2) < 0) _exit(1);
    signal(SIGCHLD, SIG_DFL);
    signal(SIGPIPE, SIG_DFL);
    execl("/system/bin/sh", "sh", "-l", (char *)NULL);
    LOG(ERROR, "can't start the shell: %s", strerror(errno));
    _exit(1);
}

int main(int argc, char **argv) {
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    const char *path = argc > 1 ? argv[1] : SOCKET_PATH;
    if (strlen(path) >= sizeof a.sun_path) return 1;
    strcpy(a.sun_path, path);

    /* Only root can change this folder, unlike /dev/socket, so no app can put its own socket here */
    if (!strcmp(path, SOCKET_PATH) && mkdir("/dev/kaos", 0755) && errno != EEXIST) {
        LOG(ERROR, "can't make /dev/kaos: %s", strerror(errno));
        return 1;
    }
    if (!strcmp(path, SOCKET_PATH) && chmod("/dev/kaos", 0755)) return 1;
    unlink(path);
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || chmod(path, 0666) || listen(s, 16)) {
        LOG(ERROR, "can't listen on %s: %s", path, strerror(errno));
        return 1;
    }
    if (chdir("/")) return 1;
    umask(077);
    signal(SIGCHLD, SIG_IGN);
    LOG(INFO, "listening on %s", path);
    for (;;) {
        int c = accept4(s, NULL, NULL, SOCK_CLOEXEC);
        if (c < 0) {
            if (errno != EINTR && errno != ECONNABORTED) sleep(1);
            continue;
        }
        pid_t p = fork();
        if (p == 0) serve(c);
        if (p < 0) LOG(ERROR, "fork: %s", strerror(errno));
        close(c);
    }
}
