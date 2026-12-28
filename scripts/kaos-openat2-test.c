/*
 * Checks that openat2() enforces its RESOLVE_* rules, as bwrap and systemd
 * rely on. Run as root: kaos-openat2-test [scratch-dir]
 * Everything happens in a private mount namespace.
 * For Android, link dynamically: static NDK binaries abort on kernel 4.9.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define NR_openat2    437
#define NO_XDEV       0x01
#define NO_MAGICLINKS 0x02
#define NO_SYMLINKS   0x04
#define BENEATH       0x08
#define IN_ROOT       0x10
#define CACHED        0x20
#define RACE_SECONDS  5

struct k_open_how { uint64_t flags, mode, resolve; };

static int failures;
static char base[400];

static int k_openat2(int dfd, const char *path, uint64_t flags, uint64_t mode, uint64_t resolve)
{
	struct k_open_how how = { flags, mode, resolve };

	return syscall(NR_openat2, dfd, path, &how, sizeof(how));
}

static void report(int ok, const char *what, const char *detail)
{
	printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, ok ? "" : ": ", ok ? "" : detail);
	fflush(stdout);
	failures += !ok;
}

static void slurp(int fd, char *buf, size_t size)
{
	ssize_t n = read(fd, buf, size - 1);

	buf[n > 0 ? n : 0] = 0;
}

/* Expects the file's content, or an errno when want is NULL. */
static void expect(const char *what, int dfd, const char *path, uint64_t flags,
		   uint64_t resolve, const char *want, int want_errno)
{
	char detail[160], buf[32] = "";
	int fd = k_openat2(dfd, path, flags | O_CLOEXEC, 0, resolve);
	int e = fd < 0 ? errno : 0;
	int ok;

	if (fd >= 0) {
		if (want && *want)
			slurp(fd, buf, sizeof(buf));
		close(fd);
	}
	if (want)
		ok = fd >= 0 && !strcmp(buf, want);
	else
		ok = fd < 0 && e == want_errno;
	if (fd >= 0)
		snprintf(detail, sizeof(detail), "opened, read \"%s\"", buf);
	else
		snprintf(detail, sizeof(detail), "errno %d (%s)", e, strerror(e));
	report(ok, what, detail);
}

static void must(int ok, const char *what)
{
	if (ok)
		return;
	perror(what);
	umount2(base, MNT_DETACH);
	rmdir(base);
	exit(2);
}

static void put(int dfd, const char *path, const char *text)
{
	int fd = openat(dfd, path, O_CREAT | O_WRONLY | O_CLOEXEC, 0600);

	must(fd >= 0 && write(fd, text, strlen(text)) == (ssize_t)strlen(text), path);
	close(fd);
}

static volatile int stop_race;
static int race_top;

/* Keeps moving root/d/e out of the root and back again. */
static void *mover(void *arg)
{
	(void)arg;
	while (!stop_race) {
		renameat(race_top, "root/d/e", race_top, "outside/e");
		renameat(race_top, "outside/e", race_top, "root/d/e");
	}
	return NULL;
}

static void test_race(int top, int root, uint64_t resolve, const char *what)
{
	unsigned long tries = 0, inside = 0, refused = 0, escaped = 0;
	char detail[160], buf[32];
	time_t end = time(NULL) + RACE_SECONDS;
	pthread_t t;

	race_top = top;
	stop_race = 0;
	must(pthread_create(&t, NULL, mover, NULL) == 0, "pthread_create");
	while (time(NULL) < end) {
		int fd = k_openat2(root, "d/e/f/../../../marker", O_RDONLY | O_CLOEXEC, 0, resolve);

		tries++;
		if (fd < 0) {
			refused++;
			continue;
		}
		slurp(fd, buf, sizeof(buf));
		close(fd);
		if (!strcmp(buf, "inside"))
			inside++;
		else
			escaped++;
	}
	stop_race = 1;
	pthread_join(t, NULL);
	snprintf(detail, sizeof(detail), "%lu escapes", escaped);
	report(!escaped && inside, what, escaped ? detail : "never opened the inside file");
	printf("      %lu tries, %lu inside, %lu refused, %lu escaped\n", tries, inside, refused, escaped);
}

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : access("/data/local/tmp", W_OK) ? "/tmp" : "/data/local/tmp";
	char magic[64];
	struct stat a, b;
	int top, root, fd;

	snprintf(base, sizeof(base), "%.300s/kaos-openat2-%d", dir, (int)getpid());
	if (unshare(CLONE_NEWNS) || mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL)) {
		perror("private mount namespace (run as root)");
		return 2;
	}
	must(mkdir(base, 0700) == 0, base);
	must(mount("tmpfs", base, "tmpfs", 0, NULL) == 0, "mount tmpfs");
	top = open(base, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	must(top >= 0, "open scratch");

	must(!mkdirat(top, "root", 0700) && !mkdirat(top, "outside", 0700) &&
	     !mkdirat(top, "root/a", 0700) && !mkdirat(top, "root/mnt", 0700) &&
	     !mkdirat(top, "root/d", 0700) && !mkdirat(top, "root/d/e", 0700) &&
	     !mkdirat(top, "root/d/e/f", 0700), "mkdir");
	put(top, "marker", "outside");
	put(top, "root/marker", "inside");
	put(top, "outside/marker", "outside");
	put(top, "root/a/file", "inside");
	must(!symlinkat("a/file", top, "root/rel") && !symlinkat("/a/file", top, "root/abs") &&
	     !symlinkat("../marker", top, "root/up") && !symlinkat("/a", top, "root/absdir"), "symlink");
	root = openat(top, "root", O_PATH | O_DIRECTORY | O_CLOEXEC);
	must(root >= 0, "open root");
	fd = openat(root, "mnt", O_PATH | O_CLOEXEC);
	snprintf(magic, sizeof(magic), "/proc/self/fd/%d", fd);
	must(mount("tmpfs", magic, "tmpfs", 0, NULL) == 0, "mount inner tmpfs");
	close(fd);
	put(root, "mnt/file", "inside");

	printf("\n-- plain opens\n");
	expect("no rules: file", root, "a/file", O_RDONLY, 0, "inside", 0);
	expect("no rules: '..' leaves the folder", root, "../marker", O_RDONLY, 0, "outside", 0);
	expect("no rules: symlink out", root, "up", O_RDONLY, 0, "outside", 0);
	expect("missing file", root, "nope", O_RDONLY, IN_ROOT, NULL, ENOENT);

	printf("\n-- IN_ROOT\n");
	expect("bwrap's open: absolute path", root, "/a", O_PATH, IN_ROOT | NO_MAGICLINKS, "", 0);
	expect("absolute path", root, "/a/file", O_RDONLY, IN_ROOT, "inside", 0);
	expect("just '/'", root, "/", O_PATH, IN_ROOT, "", 0);
	expect("'..' stays inside", root, "../../marker", O_RDONLY, IN_ROOT, "inside", 0);
	expect("'/..' stays inside", root, "/../../marker", O_RDONLY, IN_ROOT, "inside", 0);
	expect("absolute symlink", root, "abs", O_RDONLY, IN_ROOT, "inside", 0);
	expect("absolute folder symlink", root, "absdir/../marker", O_RDONLY, IN_ROOT, "inside", 0);
	expect("climbing symlink", root, "up", O_RDONLY, IN_ROOT, "inside", 0);
	expect("'..' out of an inner mount", root, "mnt/../../marker", O_RDONLY, IN_ROOT, "inside", 0);
	fd = k_openat2(root, "/..", O_PATH | O_CLOEXEC, 0, IN_ROOT);
	report(fd >= 0 && !fstat(fd, &a) && !fstat(root, &b) && a.st_ino == b.st_ino && a.st_dev == b.st_dev,
	       "'/..' is the folder itself", "different folder");
	if (fd >= 0)
		close(fd);
	fd = k_openat2(root, "/absdir/new", O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600, IN_ROOT);
	report(fd >= 0 && !fstatat(top, "root/a/new", &a, 0), "create through an absolute symlink", strerror(errno));
	if (fd >= 0)
		close(fd);

	printf("\n-- BENEATH\n");
	expect("file", root, "a/file", O_RDONLY, BENEATH, "inside", 0);
	expect("inner '..'", root, "a/../a/file", O_RDONLY, BENEATH, "inside", 0);
	expect("relative symlink", root, "rel", O_RDONLY, BENEATH, "inside", 0);
	expect("absolute path refused", root, "/a/file", O_RDONLY, BENEATH, NULL, EXDEV);
	expect("'..' out refused", root, "../marker", O_RDONLY, BENEATH, NULL, EXDEV);
	expect("late '..' out refused", root, "a/../../marker", O_RDONLY, BENEATH, NULL, EXDEV);
	expect("absolute symlink refused", root, "abs", O_RDONLY, BENEATH, NULL, EXDEV);
	expect("climbing symlink refused", root, "up", O_RDONLY, BENEATH, NULL, EXDEV);

	printf("\n-- symlinks and magic links\n");
	expect("NO_SYMLINKS: file", root, "a/file", O_RDONLY, NO_SYMLINKS, "inside", 0);
	expect("NO_SYMLINKS: last part refused", root, "rel", O_RDONLY, NO_SYMLINKS, NULL, ELOOP);
	expect("NO_SYMLINKS: middle part refused", root, "absdir/file", O_RDONLY, NO_SYMLINKS, NULL, ELOOP);
	expect("NO_SYMLINKS: O_NOFOLLOW link itself", root, "rel", O_PATH | O_NOFOLLOW, NO_SYMLINKS, "", 0);
	expect("NO_MAGICLINKS: normal symlink", root, "rel", O_RDONLY, NO_MAGICLINKS, "inside", 0);
	snprintf(magic, sizeof(magic), "/proc/self/fd/%d", root);
	expect("magic link without rules", AT_FDCWD, magic, O_PATH, 0, "", 0);
	expect("NO_MAGICLINKS: refused", AT_FDCWD, magic, O_PATH, NO_MAGICLINKS, NULL, ELOOP);
	expect("NO_MAGICLINKS: namespace link refused", AT_FDCWD, "/proc/self/ns/mnt", O_RDONLY, NO_MAGICLINKS, NULL, ELOOP);
	fd = open("/", O_PATH | O_CLOEXEC);
	expect("IN_ROOT: magic link refused", fd, magic, O_PATH, IN_ROOT, NULL, EXDEV);
	close(fd);

	printf("\n-- NO_XDEV\n");
	expect("same mount", root, "a/file", O_RDONLY, NO_XDEV, "inside", 0);
	expect("into a mount refused", root, "mnt/file", O_RDONLY, NO_XDEV, NULL, EXDEV);
	fd = openat(root, "mnt", O_PATH | O_CLOEXEC);
	expect("out of a mount refused", fd, "../marker", O_RDONLY, NO_XDEV, NULL, EXDEV);
	expect("absolute symlink to another mount refused", root, "abs", O_RDONLY, NO_XDEV, NULL, EXDEV);
	close(fd);

	printf("\n-- arguments\n");
	expect("BENEATH with IN_ROOT refused", root, "a/file", O_RDONLY, BENEATH | IN_ROOT, NULL, EINVAL);
	expect("unknown rule refused", root, "a/file", O_RDONLY, 0x40, NULL, EINVAL);
	fd = k_openat2(root, "a/file", O_RDONLY | O_CLOEXEC, 0, CACHED);
	report(fd >= 0 || errno == EAGAIN, "CACHED opens or asks for a retry", strerror(errno));
	if (fd >= 0)
		close(fd);

	printf("\n-- folders moved during the lookup\n");
	test_race(top, root, IN_ROOT, "IN_ROOT never escapes");
	test_race(top, root, BENEATH, "BENEATH never escapes");

	close(root);
	close(top);
	umount2(base, MNT_DETACH);
	rmdir(base);
	printf("\n%s: %d failure(s)\n", failures ? "FAILED" : "ALL PASSED", failures);
	return failures ? 1 : 0;
}
