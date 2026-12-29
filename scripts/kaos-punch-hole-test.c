// Tests FALLOC_FL_PUNCH_HOLE on a scratch file system; never point it at a disk in use.
// Build: aarch64-linux-android33-clang -O2 -Wall -static kaos-punch-hole-test.c -o kaos-punch-hole-test
// Run: kaos-punch-hole-test off|on DIR [SHADOW_DIR]; "on" leaves DIR/fN and SHADOW_DIR/fN for cmp after a remount.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PG 4096
#define MAXLEN (2 << 20)
#define SECONDS 15
#define PROCS 4
#define RACE_PAGES 512

static int failed;
static const char *dir, *shadow_dir;

static void check(const char *name, int ok) {
  int e = errno;
  printf("%s %s%s%s\n", ok ? "PASS" : "FAIL", name, ok ? "" : ": ", ok ? "" : strerror(e));
  failed += !ok;
  errno = 0;
}

static int punch(int fd, off_t at, off_t len) {
  return fallocate(fd, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, at, len);
}

static int make(const char *d, const char *name) {
  char p[512];
  snprintf(p, sizeof p, "%s/%s", d, name);
  return open(p, O_RDWR | O_CREAT | O_TRUNC, 0600);
}

static int all(const char *p, size_t n, char v) {
  for (size_t i = 0; i < n; i++)
    if (p[i] != v) return 0;
  return 1;
}

static void test_basic(void) {
  static char b[16 * PG];
  struct stat before, after;
  int fd = make(dir, "basic");
  memset(b, 7, sizeof b);
  check("write a file", pwrite(fd, b, sizeof b, 0) == sizeof b && fsync(fd) == 0 && fstat(fd, &before) == 0);
  check("punch whole blocks", punch(fd, 4 * PG, 4 * PG) == 0);
  check("the hole reads as zeroes, the rest is kept", pread(fd, b, sizeof b, 0) == sizeof b && all(b, 4 * PG, 7) &&
        all(b + 4 * PG, 4 * PG, 0) && all(b + 8 * PG, 8 * PG, 7));
  check("the space is freed, the size is kept", fsync(fd) == 0 && fstat(fd, &after) == 0 &&
        after.st_blocks == before.st_blocks - 4 * PG / 512 && after.st_size == before.st_size);
  check("punch parts of blocks", punch(fd, 10 * PG + 100, 2 * PG) == 0 && pread(fd, b, sizeof b, 0) == sizeof b &&
        all(b + 8 * PG, 2 * PG + 100, 7) && all(b + 10 * PG + 100, 2 * PG, 0) && all(b + 12 * PG + 100, 4 * PG - 100, 7));
  check("punch past the end", punch(fd, 15 * PG, 64 * PG) == 0 && fstat(fd, &after) == 0 && after.st_size == before.st_size);
  check("write into a hole", pwrite(fd, "x", 1, 5 * PG) == 1 && pread(fd, b, PG, 5 * PG) == PG && b[0] == 'x' && all(b + 1, PG - 1, 0));
  close(fd);
}

// Random writes, mapped writes, holes and truncates, compared with a copy in memory
static int random_ops(int id) {
  char name[16], *want = calloc(1, MAXLEN), *got = malloc(MAXLEN);
  snprintf(name, sizeof name, "f%d", id);
  int fd = make(dir, name), ops = 0;
  size_t size = 0;
  unsigned seed = 1000 + id;
  char *map = mmap(0, MAXLEN, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  for (time_t end = time(0) + SECONDS; time(0) < end; ops++) {
    size_t at = rand_r(&seed) % MAXLEN, len = 1 + rand_r(&seed) % (rand_r(&seed) % 4 ? 20000 : 300000);
    char v = 1 + rand_r(&seed) % 120;
    if (at + len > MAXLEN) len = MAXLEN - at;
    switch (rand_r(&seed) % 8) {
      case 0: case 1:
        memset(want + at, v, len);
        if (pwrite(fd, want + at, len, at) != (ssize_t)len) return printf("f%d: write: %s\n", id, strerror(errno)), 1;
        if (at + len > size) size = at + len;
        break;
      case 2:
        if (at >= size) break;
        if (at + len > size) len = size - at;
        memset(map + at, v, len);
        memset(want + at, v, len);
        break;
      case 3: case 4: case 5:
        if (punch(fd, at, len)) return printf("f%d: punch: %s\n", id, strerror(errno)), 1;
        memset(want + at, 0, len);
        break;
      case 6:
        if (rand_r(&seed) % 8) break;
        if (ftruncate(fd, at)) return printf("f%d: truncate: %s\n", id, strerror(errno)), 1;
        if (at < size) memset(want + at, 0, size - at);
        size = at;
        break;
      case 7:
        if (rand_r(&seed) % 8 == 0) fsync(fd);
        if (rand_r(&seed) % 4 == 0) posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
        if (pread(fd, got, MAXLEN, 0) != (ssize_t)size || memcmp(got, want, size)) return printf("f%d: wrong data after %d operations\n", id, ops), 1;
    }
  }
  int s = make(shadow_dir, name);
  if (pwrite(s, want, size, 0) != (ssize_t)size || fsync(s) || fsync(fd)) return 1;
  printf("f%d: %d operations\n", id, ops);
  return 0;
}

static int race_fd;
static volatile int stop;
static uint64_t *race_map;

static uint64_t tag(size_t page) { return 0x4b414f5300000000ull | page; }

static void *race_punch(void *a) {
  unsigned seed = (uintptr_t)a;
  while (!stop) punch(race_fd, (off_t)(rand_r(&seed) % RACE_PAGES) * PG, (1 + rand_r(&seed) % 16) * PG);
  return 0;
}

static void *race_map_write(void *a) {
  unsigned seed = (uintptr_t)a;
  while (!stop) {
    size_t p = rand_r(&seed) % RACE_PAGES;
    for (int i = 0; i < PG / 8; i += 64) race_map[p * PG / 8 + i] = tag(p);
  }
  return 0;
}

static void *race_write(void *a) {
  unsigned seed = (uintptr_t)a;
  uint64_t b[PG / 8];
  while (!stop) {
    size_t p = rand_r(&seed) % RACE_PAGES;
    for (int i = 0; i < PG / 8; i++) b[i] = tag(p);
    if (pwrite(race_fd, b, PG, (off_t)p * PG) != PG) break;
    if (rand_r(&seed) % 256 == 0) sync_file_range(race_fd, 0, 0, SYNC_FILE_RANGE_WRITE);
  }
  return 0;
}

// The case behind CVE-2015-8839: holes against mapped and normal writes to the same pages
static int race(void) {
  pthread_t t[6];
  void *(*f[6])(void *) = {race_punch, race_punch, race_map_write, race_map_write, race_write, race_write};
  race_fd = make(dir, "race");
  if (ftruncate(race_fd, RACE_PAGES * PG)) return 1;
  race_map = mmap(0, RACE_PAGES * PG, PROT_READ | PROT_WRITE, MAP_SHARED, race_fd, 0);
  for (uintptr_t i = 0; i < 6; i++) pthread_create(&t[i], 0, f[i], (void *)(i + 1));
  sleep(SECONDS);
  stop = 1;
  for (int i = 0; i < 6; i++) pthread_join(t[i], 0);
  fsync(race_fd);
  posix_fadvise(race_fd, 0, 0, POSIX_FADV_DONTNEED);
  for (size_t p = 0; p < RACE_PAGES; p++)
    for (int i = 0; i < PG / 8; i++) {
      uint64_t v = race_map[p * PG / 8 + i];
      if (v && v != tag(p)) return printf("race: page %zu holds foreign data\n", p), 1;
    }
  return 0;
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  dir = argv[2];
  shadow_dir = argc > 3 ? argv[3] : argv[2];
  if (!strcmp(argv[1], "off")) {
    int fd = make(dir, "off");
    check("switched off: punching is refused", pwrite(fd, "abc", 3, 0) == 3 && punch(fd, 0, PG) == -1 && errno == EOPNOTSUPP);
    return failed != 0;
  }
  test_basic();
  fflush(stdout);
  pid_t pid[PROCS + 1];
  for (int i = 0; i <= PROCS; i++)
    if ((pid[i] = fork()) == 0) {
      int r = i < PROCS ? random_ops(i) : race();
      fflush(stdout);
      _exit(r);
    }
  for (int i = 0; i <= PROCS; i++) {
    int st;
    waitpid(pid[i], &st, 0);
    check(i < PROCS ? "random operations match the copy in memory" : "holes against writers leave no foreign data", st == 0);
  }
  printf("%d failed\n", failed);
  return failed != 0;
}
