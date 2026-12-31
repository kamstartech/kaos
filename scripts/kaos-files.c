/* kaos-files: shows Android's shared storage inside a Linux system as an SD card.
 *
 *   kaos-files SOURCE MOUNTPOINT UID GID
 *
 * Android checks who opens a file; this runs as root, so it is let in, and new files get Android's own owner.
 * Changed files are reported to Android, so its apps list them.
 * Every file is shown as owned by UID:GID. Stays in the foreground; SIGTERM unmounts.
 */
#define _GNU_SOURCE
#ifndef FUSE_USE_VERSION
#define FUSE_USE_VERSION 316
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fuse.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static const char *source, *mountpoint;
static uid_t uid;
static gid_t gid;

/* Other apps' own folders, which Android's file manager hides too; names there ignore case */
static int hidden(const char *p) {
    static const char *const dirs[] = {"/Android/data", "/Android/obb"};
    for (size_t i = 0; i < sizeof(dirs) / sizeof(*dirs); i++) {
        size_t n = strlen(dirs[i]);
        if (!strncasecmp(p, dirs[i], n) && (!p[n] || p[n] == '/')) return 1;
    }
    return 0;
}

/* Full paths, because Android replaces its mount when its storage service restarts */
static int full(char *out, const char *path) {
    if (hidden(path)) return -ENOENT;
    return snprintf(out, PATH_MAX, "%s%s", source, path) >= PATH_MAX ? -ENAMETOOLONG : 0;
}

#define FULL(name, path) char name[PATH_MAX]; do { int e_ = full(name, path); if (e_) return e_; } while (0)
#define RESULT(call) return (call) < 0 ? -errno : 0

/* Android's Gallery and other apps list only files Android was told about, and it doesn't notice ours */
#ifndef SCANNER
#define SCANNER "/system/bin/content"
#endif
#define SCAN_ARGS(path) "content", "call", "--uri", "content://media", "--method", "scan_file", "--arg", path, NULL
#define ANDROID_PATH "/storage/emulated/0"
#define QUIET 2     /* seconds without changes before telling Android */
#define LONGEST 60  /* but never wait longer than this */
#define MOST 32     /* more changes than this become one scan of the folder they share */

extern char **environ;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static char *changes[MOST];
static int count;
static time_t first, last;
static volatile sig_atomic_t untold;

static time_t now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec;
}

/* Whether path is dir or inside it; "" is the whole storage */
static int inside(const char *path, const char *dir) {
    size_t n = strlen(dir);
    return !strncmp(path, dir, n) && (!path[n] || path[n] == '/');
}

static void changed(const char *path) {
    pthread_mutex_lock(&lock);
    untold = 1;
    last = now();
    if (!count) first = last;
    int known = 0;
    for (int i = 0; i < count && !known; i++) known = inside(path, changes[i]);
    if (!known && count == MOST) {
        char *dir = changes[0];
        for (int i = 1; i <= MOST; i++)
            while (!inside(i < MOST ? changes[i] : path, dir)) *strrchr(dir, '/') = 0;
        while (count > 1) free(changes[--count]);
    } else if (!known) {
        char *copy = strdup(path);
        if (copy) changes[count++] = copy;
    }
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
}

static void tell(const char *path) {
    char p[PATH_MAX];
    if (snprintf(p, sizeof p, ANDROID_PATH "%s", path) >= (int)sizeof p) return;
    char *args[] = {SCAN_ARGS(p)};
    posix_spawn_file_actions_t files;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_addopen(&files, 1, "/dev/null", O_WRONLY, 0);
    pid_t pid;
    int err = posix_spawn(&pid, SCANNER, &files, NULL, args, environ);
    posix_spawn_file_actions_destroy(&files);
    if (err) fprintf(stderr, "kaos-files: can't start %s: %s\n", SCANNER, strerror(err));
    else while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
}

static void *teller(void *unused) {
    for (;;) {
        char *batch[MOST];
        pthread_mutex_lock(&lock);
        while (!count) pthread_cond_wait(&wake, &lock);
        while (now() - last < QUIET && now() - first < LONGEST) {
            pthread_mutex_unlock(&lock);
            sleep(1);
            pthread_mutex_lock(&lock);
        }
        int n = count;
        memcpy(batch, changes, sizeof batch);
        count = 0;
        pthread_mutex_unlock(&lock);
        for (int i = 0; i < n; i++) {
            tell(batch[i]);
            free(batch[i]);
        }
        pthread_mutex_lock(&lock);
        if (!count) untold = 0;
        pthread_mutex_unlock(&lock);
    }
    return unused;
}

static void *start(struct fuse_conn_info *conn, struct fuse_config *cfg) {
    (void)conn; (void)cfg;
    pthread_t t;
    if (!pthread_create(&t, NULL, teller, NULL)) pthread_detach(t);
    return NULL;
}

#define RESULT_CHANGED(call, path) do { if ((call) < 0) return -errno; changed(path); return 0; } while (0)

static void ours(struct stat *st) {
    st->st_uid = uid;
    st->st_gid = gid;
    st->st_mode = (st->st_mode & S_IFMT) | (S_ISDIR(st->st_mode) ? 0700 : 0600);
}

static int k_getattr(const char *path, struct stat *st, struct fuse_file_info *fi) {
    if (fi) {
        if (fstat((int)fi->fh, st) < 0) return -errno;
    } else {
        FULL(p, path);
        if (lstat(p, st) < 0) return -errno;
    }
    ours(st);
    return 0;
}

static int k_readdir(const char *path, void *buf, fuse_fill_dir_t fill, off_t off, struct fuse_file_info *fi,
                     enum fuse_readdir_flags flags) {
    (void)off; (void)fi;
    FULL(p, path);
    DIR *d = opendir(p);
    if (!d) return -errno;
    struct dirent *e;
    for (errno = 0; (e = readdir(d)); errno = 0) {
        char child[PATH_MAX];
        if (snprintf(child, sizeof child, "%s/%s", path[1] ? path : "", e->d_name) < (int)sizeof child && hidden(child)) continue;
        struct stat st = {.st_ino = e->d_ino, .st_mode = (mode_t)e->d_type << 12};
        enum fuse_fill_dir_flags have = 0;
        if ((flags & FUSE_READDIR_PLUS) && !fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW)) {
            ours(&st);
            have = FUSE_FILL_DIR_PLUS;
        }
        if (fill(buf, e->d_name, &st, 0, have)) break;
    }
    int err = errno;
    closedir(d);
    return -err;
}

static int k_open(const char *path, struct fuse_file_info *fi) {
    FULL(p, path);
    int fd = open(p, (fi->flags & ~(O_CREAT | O_EXCL | O_APPEND | O_DIRECT)) | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return -errno;
    fi->fh = (uint64_t)fd;
    return 0;
}

static int k_create(const char *path, mode_t mode, struct fuse_file_info *fi) {
    (void)mode;
    FULL(p, path);
    int fd = open(p, (fi->flags & ~(O_APPEND | O_DIRECT)) | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0660);
    if (fd < 0) return -errno;
    fi->fh = (uint64_t)fd;
    return 0;
}

static int k_read(const char *path, char *buf, size_t size, off_t off, struct fuse_file_info *fi) {
    (void)path;
    size_t done = 0;
    while (done < size) {
        ssize_t n = pread((int)fi->fh, buf + done, size - done, off + (off_t)done);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return -errno;
        if (!n) break;
        done += (size_t)n;
    }
    return (int)done;
}

static int k_write(const char *path, const char *buf, size_t size, off_t off, struct fuse_file_info *fi) {
    (void)path;
    size_t done = 0;
    while (done < size) {
        ssize_t n = pwrite((int)fi->fh, buf + done, size - done, off + (off_t)done);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return done ? (int)done : -errno;
        done += (size_t)n;
    }
    return (int)done;
}

/* Closing a copy reports write errors without ending the file's use */
static int k_flush(const char *path, struct fuse_file_info *fi) { (void)path; RESULT(close(dup((int)fi->fh))); }
static int k_release(const char *path, struct fuse_file_info *fi) {
    close((int)fi->fh);
    if ((fi->flags & O_ACCMODE) != O_RDONLY) changed(path);
    return 0;
}
static int k_fsync(const char *path, int data, struct fuse_file_info *fi) {
    (void)path;
    RESULT(data ? fdatasync((int)fi->fh) : fsync((int)fi->fh));
}

static int k_truncate(const char *path, off_t size, struct fuse_file_info *fi) {
    if (fi) RESULT(ftruncate((int)fi->fh, size));
    FULL(p, path);
    RESULT_CHANGED(truncate(p, size), path);
}

static int k_utimens(const char *path, const struct timespec tv[2], struct fuse_file_info *fi) {
    if (fi) RESULT(futimens((int)fi->fh, tv));
    FULL(p, path);
    RESULT_CHANGED(utimensat(AT_FDCWD, p, tv, AT_SYMLINK_NOFOLLOW), path);
}

/* Android needs this folder by name, and moving it would show the hidden ones */
static int fixed(const char *path) { return !strcasecmp(path, "/Android"); }

static int k_mkdir(const char *path, mode_t mode) { (void)mode; FULL(p, path); RESULT(mkdir(p, 0770)); }
static int k_unlink(const char *path) { FULL(p, path); RESULT_CHANGED(unlink(p), path); }
static int k_rmdir(const char *path) { if (fixed(path)) return -EACCES; FULL(p, path); RESULT_CHANGED(rmdir(p), path); }

static int k_rename(const char *from, const char *to, unsigned flags) {
    if (fixed(from) || fixed(to)) return -EACCES;
    FULL(a, from);
    FULL(b, to);
    if (flags & ~1u) return -EINVAL; /* 1: don't replace a file */
    struct stat x, y;
    if (flags && !lstat(b, &y) && !(!lstat(a, &x) && x.st_dev == y.st_dev && x.st_ino == y.st_ino)) return -EEXIST;
    if (rename(a, b) < 0) return -errno;
    changed(from);
    changed(to);
    return 0;
}

static int k_statfs(const char *path, struct statvfs *st) { FULL(p, path); RESULT(statvfs(p, st)); }

/* An SD card keeps no owners or permissions; programs that set them when copying shouldn't fail */
static int k_chmod(const char *path, mode_t mode, struct fuse_file_info *fi) { (void)path; (void)mode; (void)fi; return 0; }
static int k_chown(const char *path, uid_t u, gid_t g, struct fuse_file_info *fi) { (void)path; (void)u; (void)g; (void)fi; return 0; }

static const struct fuse_operations ops = {
    .init = start,
    .getattr = k_getattr, .readdir = k_readdir, .open = k_open, .create = k_create, .read = k_read, .write = k_write,
    .flush = k_flush, .release = k_release, .fsync = k_fsync, .truncate = k_truncate, .utimens = k_utimens,
    .mkdir = k_mkdir, .unlink = k_unlink, .rmdir = k_rmdir, .rename = k_rename, .statfs = k_statfs,
    .chmod = k_chmod, .chown = k_chown,
};

/* Android's libfuse can't end its threads, so its own handler would hang and leave a dead mount */
static void stop(int sig) {
    (void)sig;
    umount2(mountpoint, MNT_DETACH);
    if (untold && !fork()) execl(SCANNER, SCAN_ARGS(ANDROID_PATH)); /* no time left to go one by one */
    _exit(0);
}

int main(int argc, char **argv) {
    if (argc != 5) {
        fprintf(stderr, "Usage: kaos-files SOURCE MOUNTPOINT UID GID\n");
        return 2;
    }
    source = argv[1];
    mountpoint = argv[2];
    uid = (uid_t)strtoul(argv[3], NULL, 10);
    gid = (gid_t)strtoul(argv[4], NULL, 10);
    umask(0);
    signal(SIGTERM, stop); /* libfuse keeps handlers that are already set */
    signal(SIGINT, stop);
    signal(SIGHUP, SIG_IGN);
    char *args[] = {argv[0], argv[2], "-f", "-o", "allow_other,default_permissions,nosuid,nodev,noexec,fsname=Android", NULL};
    return fuse_main(5, args, &ops, NULL);
}
