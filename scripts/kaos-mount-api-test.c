/*
 * Checks the kernel's new mount API the way systemd 262 uses it to set up
 * service credentials. Run as root: kaos-mount-api-test [scratch-dir]
 * Everything happens in a private mount namespace.
 * For Android, link dynamically: static NDK binaries abort on kernel 4.9.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

/* Same numbers on arm64 and x86_64; defined here so old headers work too. */
#define NR_open_tree     428
#define NR_move_mount    429
#define NR_fsopen        430
#define NR_fsconfig      431
#define NR_fsmount       432
#define NR_mount_setattr 442

#define K_CLOEXEC        1u  /* FSOPEN_CLOEXEC, FSMOUNT_CLOEXEC */
#define K_SET_FLAG       0u
#define K_SET_STRING     1u
#define K_CMD_CREATE     6u
#define K_CMD_RECONF     7u
#define K_RDONLY         0x1u
#define K_NOSUID         0x2u
#define K_NODEV          0x4u
#define K_NOEXEC         0x8u
#define K_NOSYMFOLLOW    0x200000u
#define K_TREE_CLONE     1u
#define K_F_EMPTY_PATH   0x4u
#define K_AT_EMPTY_PATH  0x1000
#define K_AT_RECURSIVE   0x8000
#define ROUNDS           200

struct k_mount_attr { uint64_t set, clr, propagation, userns_fd; };

static int failures;
static char target[512];

static int check(int ok, const char *what)
{
	int e = errno;

	if (ok)
		printf("PASS  %s\n", what);
	else
		printf("FAIL  %s (errno %d: %s)\n", what, e, strerror(e));
	fflush(stdout);
	failures += !ok;
	return ok;
}

/* Later steps depend on this one, so stop here if it fails. */
static void need(int ok, const char *what)
{
	if (check(ok, what))
		return;
	printf("\nSTOPPED: the remaining steps need the one that failed.\n");
	umount2(target, MNT_DETACH);
	rmdir(target);
	exit(1);
}

static int fs_config(int fd, unsigned cmd, const char *key, const char *value)
{
	return syscall(NR_fsconfig, fd, cmd, key, value, 0);
}

static int attach_mount(int mfd)
{
	return syscall(NR_move_mount, mfd, "", AT_FDCWD, target, K_F_EMPTY_PATH);
}

/* Creates a detached credentials fs like fsmount_credentials_fs(). */
static int new_mount(int *fs_fd, const char **fs)
{
	unsigned attrs = K_NODEV | K_NOEXEC | K_NOSUID;
	int fd, mfd;

	*fs = "tmpfs";
	fd = syscall(NR_fsopen, "tmpfs", K_CLOEXEC);
	if (fd < 0)
		return -1;
	if (fs_config(fd, K_SET_STRING, "nr_inodes", "1024") ||
	    fs_config(fd, K_SET_STRING, "size", "1048576"))
		goto fail;
	if (fs_config(fd, K_SET_FLAG, "noswap", NULL)) {
		if (errno != EINVAL)
			goto fail;
		close(fd);
		*fs = "ramfs";
		fd = syscall(NR_fsopen, "ramfs", K_CLOEXEC);
		if (fd < 0)
			return -1;
	}
	if (fs_config(fd, K_SET_STRING, "mode", "0700") ||
	    fs_config(fd, K_CMD_CREATE, NULL, NULL))
		goto fail;
	mfd = syscall(NR_fsmount, fd, K_CLOEXEC, attrs | K_NOSYMFOLLOW);
	if (mfd < 0 && errno == EINVAL)
		mfd = syscall(NR_fsmount, fd, K_CLOEXEC, attrs);
	if (mfd < 0)
		goto fail;
	*fs_fd = fd;
	return mfd;
fail:
	{
		int e = errno;

		close(fd);
		errno = e;
	}
	return -1;
}

static int open_dir(int mfd)
{
	return openat(mfd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
}

static int write_file(int dir, const char *name)
{
	int fd = openat(dir, name, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
	int ok;

	if (fd < 0)
		return 0;
	ok = write(fd, "secret", 6) == 6 && fchmod(fd, 0400) == 0;
	return close(fd) == 0 && ok;
}

static int read_file(int dir, const char *name)
{
	char buf[16];
	int fd = openat(dir, name, O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0)
		return 0;
	n = read(fd, buf, sizeof(buf));
	close(fd);
	return n == 6 && !memcmp(buf, "secret", 6);
}

static int is_readonly(int dir)
{
	int fd = openat(dir, "new", O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);

	if (fd >= 0) {
		close(fd);
		unlinkat(dir, "new", 0);
		errno = 0;
		return 0;
	}
	return errno == EROFS;
}

static void test_credentials(void)
{
	const char *fs;
	struct stat st;
	int fs_fd = -1, mfd, dfd, tfd;

	printf("\n-- systemd 262 credential setup\n");
	mfd = new_mount(&fs_fd, &fs);
	need(mfd >= 0, "create a detached mount");
	printf("      using %s\n", fs);
	need(fstat(mfd, &st) == 0 && S_ISDIR(st.st_mode), "mount fd is a directory");
	check(syscall(NR_fsmount, fs_fd, K_CLOEXEC, 0) < 0, "second fsmount() is refused");
	dfd = open_dir(mfd);
	need(dfd >= 0, "open the detached mount (was the 243/CREDENTIALS failure)");
	need(write_file(dfd, "cred"), "write a credential before attaching");
	check(fchmod(dfd, 0500) == 0, "make the directory read-only");
	fs_config(fs_fd, K_SET_FLAG, "noswap", NULL);
	need(fs_config(fs_fd, K_SET_FLAG, "ro", NULL) == 0, "set the ro flag");
	need(fs_config(fs_fd, K_CMD_RECONF, NULL, NULL) == 0, "reconfigure to read-only");
	check(is_readonly(dfd), "writes now fail with EROFS");
	need(attach_mount(mfd) == 0, "attach with move_mount()");
	close(mfd);
	close(fs_fd);

	tfd = open(target, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	check(tfd >= 0 && read_file(tfd, "cred"), "read the credential at its path");
	check(tfd >= 0 && is_readonly(tfd), "attached mount is read-only");
	if (tfd >= 0)
		close(tfd);

	need(umount2(target, MNT_DETACH) == 0, "lazy unmount while a folder is open");
	check(read_file(dfd, "cred"), "open folder still works after the unmount");
	close(dfd);
}

static void test_dissolve(void)
{
	const char *fs;
	int fs_fd, mfd, dfd;

	printf("\n-- closing a mount that was never attached\n");
	mfd = new_mount(&fs_fd, &fs);
	need(mfd >= 0, "create a detached mount");
	dfd = open_dir(mfd);
	need(dfd >= 0 && write_file(dfd, "cred"), "open it and write a file");
	close(mfd);
	close(fs_fd);
	check(read_file(dfd, "cred"), "open folder still works after closing the mount");
	close(dfd);
}

static void test_open_tree(void)
{
	struct k_mount_attr attr = { .set = K_RDONLY };
	/* systemd passes -EBADF when it has no user namespace. */
	struct k_mount_attr unused_fd = {
		.set = K_NOSUID | K_NODEV | K_NOEXEC,
		.userns_fd = (uint64_t)-EBADF,
	};
	const char *fs;
	int fs_fd, mfd, orig, tree, dir, tfd;

	printf("\n-- open_tree() clone and mount_setattr()\n");
	mfd = new_mount(&fs_fd, &fs);
	need(mfd >= 0 && attach_mount(mfd) == 0, "attach a writable mount");
	close(mfd);
	close(fs_fd);
	orig = open(target, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	need(orig >= 0 && write_file(orig, "cred"), "write a file to it");

	tree = syscall(NR_open_tree, AT_FDCWD, target, K_TREE_CLONE | O_CLOEXEC);
	need(tree >= 0, "clone it with open_tree()");
	dir = open_dir(tree);
	need(dir >= 0 && read_file(dir, "cred"), "read through the detached clone");
	check(syscall(NR_mount_setattr, tree, "", K_AT_EMPTY_PATH, &attr, sizeof(attr)) == 0,
	      "make the detached clone read-only");
	check(syscall(NR_mount_setattr, tree, "", K_AT_EMPTY_PATH | K_AT_RECURSIVE,
		      &unused_fd, sizeof(unused_fd)) == 0,
	      "unused userns_fd is ignored (was the logind 226/NAMESPACE failure)");
	check(is_readonly(dir), "clone is read-only");
	close(dir);
	check(write_file(orig, "other"), "original is still writable");

	need(attach_mount(tree) == 0, "attach the clone on top");
	close(tree);
	tfd = open(target, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	check(tfd >= 0 && read_file(tfd, "cred") && is_readonly(tfd),
	      "attached clone is readable and read-only");
	if (tfd >= 0)
		close(tfd);
	check(umount2(target, 0) == 0, "unmount the clone");
	close(orig);
	check(umount2(target, 0) == 0, "unmount the original");
}

/* Is the newest mount at target in a shared peer group? */
static int is_shared(void)
{
	char line[1024], path[512];
	int shared = -1;
	FILE *f = fopen("/proc/self/mountinfo", "re");

	while (f && fgets(line, sizeof(line), f))
		if (sscanf(line, "%*d %*d %*s %*s %511s", path) == 1 && !strcmp(path, target))
			shared = strstr(line, " shared:") != NULL;
	if (f)
		fclose(f);
	return shared;
}

static int set_propagation(int dfd, const char *path, uint64_t type)
{
	struct k_mount_attr attr = { .propagation = type };

	return syscall(NR_mount_setattr, dfd, path, K_AT_EMPTY_PATH | K_AT_RECURSIVE,
		       &attr, sizeof(attr));
}

static void test_propagation(void)
{
	const char *fs;
	int fs_fd, mfd, tree;

	printf("\n-- mount_setattr() propagation\n");
	mfd = new_mount(&fs_fd, &fs);
	need(mfd >= 0 && attach_mount(mfd) == 0, "attach a mount");
	close(mfd);
	close(fs_fd);
	check(set_propagation(AT_FDCWD, target, MS_SHARED) == 0 && is_shared() == 1, "make it shared");
	tree = syscall(NR_open_tree, AT_FDCWD, target, K_TREE_CLONE | O_CLOEXEC | K_AT_RECURSIVE);
	need(tree >= 0, "clone it");
	check(set_propagation(tree, "", MS_PRIVATE) == 0,
	      "make the detached clone private (was the localed 226/NAMESPACE failure)");
	check(is_shared() == 1, "original is still shared");
	close(tree);
	check(set_propagation(AT_FDCWD, target, MS_SLAVE) == 0 && is_shared() == 0, "make it a slave");
	check(set_propagation(AT_FDCWD, target, MS_PRIVATE) == 0 && is_shared() == 0, "make it private");
	check(set_propagation(AT_FDCWD, target, MS_PRIVATE | MS_SHARED) < 0 && errno == EINVAL,
	      "two types at once are refused");
	check(mkdirat(AT_FDCWD, strcat(target, "/sub"), 0700) == 0 &&
	      set_propagation(AT_FDCWD, target, MS_PRIVATE) < 0 && errno == EINVAL,
	      "a folder that isn't a mount is refused");
	*strrchr(target, '/') = 0;
	check(umount2(target, 0) == 0, "unmount it");
}

static void test_repeat(void)
{
	const char *fs;
	int i, fs_fd, mfd, dfd, ok = 1;

	printf("\n-- repeated attach and unmount\n");
	for (i = 0; ok && i < ROUNDS; i++) {
		mfd = new_mount(&fs_fd, &fs);
		if (mfd < 0) {
			ok = 0;
			break;
		}
		dfd = open_dir(mfd);
		ok = dfd >= 0 && write_file(dfd, "cred");
		if (dfd >= 0)
			close(dfd);
		/* Every other round drops the mount without attaching it. */
		if (ok && i % 2)
			ok = attach_mount(mfd) == 0;
		close(mfd);
		close(fs_fd);
		if (ok && i % 2)
			ok = umount2(target, 0) == 0;
	}
	check(ok, "200 rounds");
}

int main(int argc, char **argv)
{
	const char *base = argc > 1 ? argv[1] : access("/data/local/tmp", W_OK) ? "/tmp" : "/data/local/tmp";

	if (snprintf(target, sizeof(target), "%s/kaos-mount-%d", base, (int)getpid()) >= (int)sizeof(target)) {
		fprintf(stderr, "path too long\n");
		return 2;
	}
	if (unshare(CLONE_NEWNS) || mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL)) {
		perror("private mount namespace (run as root)");
		return 2;
	}
	/* The PID is unique enough; no need for mkdtemp() randomness. */
	if (mkdir(target, 0700)) {
		perror(target);
		return 2;
	}

	test_credentials();
	test_dissolve();
	test_open_tree();
	test_propagation();
	test_repeat();

	rmdir(target);
	printf("\n%s: %d failure(s)\n", failures ? "FAILED" : "ALL PASSED", failures);
	return failures ? 1 : 0;
}
