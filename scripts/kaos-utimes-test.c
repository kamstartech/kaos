/*
 * Checks utimensat() with AT_EMPTY_PATH, which systemd 262 uses to touch files.
 * Run as root: kaos-utimes-test [scratch-dir]
 * For Android, link dynamically: static NDK binaries abort on kernel 4.9.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define EMPTY_PATH 0x1000

static int failures;

static int touch(int dfd, const char *path, const struct timespec *ts, int flags)
{
	return syscall(SYS_utimensat, dfd, path, ts, flags);
}

static void report(int ok, const char *what)
{
	printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, ok ? "" : ": ", ok ? "" : strerror(errno));
	failures += !ok;
}

/* Sets a known time through fd and checks that exactly this object got it. */
static void set_and_check(const char *what, int fd, const char *path, time_t when)
{
	struct timespec ts[2] = { { when, 0 }, { when, 0 } };
	struct stat st;

	errno = 0;
	report(!touch(fd, "", ts, EMPTY_PATH) && !lstat(path, &st) && st.st_mtime == when, what);
}

static void refused(const char *what, int ret, int want)
{
	report(ret < 0 && errno == want, what);
}

int main(int argc, char **argv)
{
	char dir[300], file[320], link[320];
	struct stat st;
	int fd, opath, lfd, dfd;

	snprintf(dir, sizeof(dir), "%s/kaos-utimes-XXXXXX", argc > 1 ? argv[1] : "/data/local/tmp");
	if (!mkdtemp(dir)) {
		perror(dir);
		return 1;
	}
	snprintf(file, sizeof(file), "%s/file", dir);
	snprintf(link, sizeof(link), "%s/link", dir);
	fd = open(file, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	opath = open(file, O_PATH | O_CLOEXEC);
	if (fd < 0 || opath < 0 || symlink("file", link)) {
		perror("setup");
		return 1;
	}
	lfd = open(link, O_PATH | O_NOFOLLOW | O_CLOEXEC);
	dfd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);

	set_and_check("open file", fd, file, 1000000);
	set_and_check("O_PATH file", opath, file, 2000000);
	set_and_check("folder", dfd, dir, 3000000);
	set_and_check("symlink itself", lfd, link, 4000000);
	report(!stat(file, &st) && st.st_mtime == 2000000, "symlink's target left alone");
	report(!touch(opath, "", NULL, EMPTY_PATH) && !stat(file, &st) && st.st_mtime > 4000000, "current time");
	report(!touch(dfd, "file", NULL, EMPTY_PATH), "a name still works with the flag");
	report(!touch(fd, NULL, NULL, 0), "futimens still works");

	refused("empty path without the flag refused", touch(fd, "", NULL, 0), ENOENT);
	refused("NULL path with the flag refused", touch(fd, NULL, NULL, EMPTY_PATH), EINVAL);
	refused("unknown flag refused", touch(fd, "", NULL, EMPTY_PATH | 0x4), EINVAL);
	refused("bad fd refused", touch(-1, "", NULL, EMPTY_PATH), EBADF);

	unlink(link);
	unlink(file);
	rmdir(dir);
	printf("\n%s: %d failure(s)\n", failures ? "FAILED" : "ALL PASSED", failures);
	return failures ? 1 : 0;
}
