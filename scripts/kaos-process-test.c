// Tests MAP_FIXED_NOREPLACE, MADV_WIPEONFORK, MADV_FREE and pidfd_getfd() in our 4.9 kernel.
// Build: aarch64-linux-android33-clang -O2 -Wall -static kaos-process-test.c -o kaos-process-test
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#define NOREPLACE 0x100000
#define WIPEONFORK 18
#define KEEPONFORK 19
#define NR_PIDFD_OPEN 434
#define NR_PIDFD_GETFD 438

static int failed;

static void check(const char *name, int ok) {
  int e = errno;
  printf("%s %s%s%s\n", ok ? "PASS" : "FAIL", name, ok ? "" : ": ", ok ? "" : strerror(e));
  failed += !ok;
  errno = 0;
}

static char *anon(void *at, size_t n, int flags) {
  return mmap(at, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | flags, -1, 0);
}

// Value a forked child reads at p, or -1
static int in_child(char *p) {
  int st;
  pid_t pid = fork();
  if (pid == 0) {
    int v = *p;
    *p = 9;
    _exit(*p == 9 ? v : 99);
  }
  return pid > 0 && waitpid(pid, &st, 0) == pid && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static void test_noreplace(void) {
  long pg = sysconf(_SC_PAGESIZE);
  char *a = anon(0, 4 * pg, 0);
  munmap(a + 2 * pg, 2 * pg);
  *a = 7;
  check("noreplace refuses a used address", anon(a, pg, NOREPLACE) == MAP_FAILED && errno == EEXIST);
  check("noreplace refuses a partly used range", anon(a + pg, 2 * pg, NOREPLACE) == MAP_FAILED && errno == EEXIST);
  check("noreplace keeps the old contents", *a == 7);
  check("noreplace takes a free address", anon(a + 2 * pg, pg, NOREPLACE) == a + 2 * pg);
  check("plain MAP_FIXED still replaces", anon(a, pg, MAP_FIXED) == a && *a == 0);
}

static void test_wipeonfork(void) {
  long pg = sysconf(_SC_PAGESIZE);
  char *a = anon(0, 3 * pg, 0);
  memset(a, 7, 3 * pg);
  check("wipeonfork accepted", madvise(a + pg, pg, WIPEONFORK) == 0);
  check("child sees zeroes", in_child(a + pg) == 0);
  check("neighbouring pages are copied", in_child(a) == 7 && in_child(a + 2 * pg) == 7);
  check("parent keeps its data", a[pg] == 7);
  check("keeponfork undoes it", madvise(a + pg, pg, KEEPONFORK) == 0 && in_child(a + pg) == 7);
  char *s = mmap(0, pg, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  check("wipeonfork refuses shared memory", madvise(s, pg, WIPEONFORK) == -1 && errno == EINVAL);
}

static void test_free(void) {
  long pg = sysconf(_SC_PAGESIZE);
  char *a = anon(0, pg, 0);
  char *s = mmap(0, pg, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  *a = *s = 7;
  check("free accepts private memory", madvise(a, pg, MADV_FREE) == 0 && (*a == 0 || *a == 7));
  check("free refuses shared memory", madvise(s, pg, MADV_FREE) == -1 && errno == EINVAL);
  check("refused memory keeps its data", *s == 7);
}

static void test_getfd(void) {
  int p[2], ready[2];
  char c = 0;
  if (pipe(p) || pipe(ready)) return check("pipe", 0);
  pid_t pid = fork();
  if (pid == 0) {
    int fd = fcntl(p[1], F_DUPFD, 200);
    if (write(ready[1], &fd, sizeof fd) < 0) _exit(1);
    for (;;) pause();
  }
  close(p[1]);
  int theirs = -1;
  if (read(ready[0], &theirs, sizeof theirs) != sizeof theirs) theirs = -1;
  int pfd = syscall(NR_PIDFD_OPEN, pid, 0);
  check("pidfd_open", pfd >= 0);
  int fd = syscall(NR_PIDFD_GETFD, pfd, theirs, 0);
  check("pidfd_getfd copies a file", fd >= 0);
  check("the copy closes on exec", fd >= 0 && fcntl(fd, F_GETFD) == FD_CLOEXEC);
  check("the copy is the same pipe", fd >= 0 && write(fd, "x", 1) == 1 && read(p[0], &c, 1) == 1 && c == 'x');
  check("unknown fd gives EBADF", syscall(NR_PIDFD_GETFD, pfd, 999, 0) == -1 && errno == EBADF);
  check("unknown flags give EINVAL", syscall(NR_PIDFD_GETFD, pfd, theirs, 1) == -1 && errno == EINVAL);
  check("a non-pidfd gives EBADF", syscall(NR_PIDFD_GETFD, p[0], theirs, 0) == -1 && errno == EBADF);
  if (getuid()) {
    int init = syscall(NR_PIDFD_OPEN, 1, 0);
    check("another user's process gives EPERM", syscall(NR_PIDFD_GETFD, init, 0, 0) == -1 && errno == EPERM);
  }
  kill(pid, SIGKILL);
  waitpid(pid, 0, 0);
  check("an exited process gives ESRCH", syscall(NR_PIDFD_GETFD, pfd, theirs, 0) == -1 && errno == ESRCH);
}

int main(void) {
  test_noreplace();
  test_wipeonfork();
  test_free();
  test_getfd();
  printf("%d failed\n", failed);
  return failed != 0;
}
