/*
 * Checks that uevent files accept "ACTION UUID", which udevadm trigger sends.
 * Run as root: kaos-uevent-test. Uses harmless "change" events of /dev/null.
 * For Android, link dynamically: static NDK binaries abort on kernel 4.9.
 */
#include <fcntl.h>
#include <linux/netlink.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define TARGET "/devices/virtual/mem/null"
#define UUID   "fe4d7c9d-b8c6-4a70-9ef1-3d8a58d18eed"

static int failures;

/* Sends one request and looks for want in the event; NULL means no event. */
static void check(int sock, const char *what, const char *request, const char *want)
{
	char buf[8192];
	int fd = open("/sys" TARGET "/uevent", O_WRONLY | O_CLOEXEC);
	int event = 0, found = 0, ok;
	struct pollfd p = { sock, POLLIN, 0 };
	ssize_t n;

	if (fd < 0 || write(fd, request, strlen(request)) < 0)
		perror(what);
	close(fd);
	while (poll(&p, 1, 300) > 0 && (n = recv(sock, buf, sizeof(buf) - 1, 0)) > 0) {
		buf[n] = 0;
		if (strcmp(buf, "change@" TARGET))
			continue;
		event = 1;
		for (char *s = buf; s < buf + n; s += strlen(s) + 1)
			found |= want && !strcmp(s, want);
		break;
	}
	ok = want ? found : !event;
	printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	failures += !ok;
}

int main(void)
{
	struct sockaddr_nl a = { .nl_family = AF_NETLINK, .nl_groups = 1 };
	int sock = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);

	if (sock < 0 || bind(sock, (struct sockaddr *)&a, sizeof(a))) {
		perror("netlink");
		return 1;
	}
	check(sock, "plain action", "change", "ACTION=change");
	check(sock, "action with UUID", "change " UUID, "SYNTH_UUID=" UUID);
	check(sock, "action with UUID and newline", "change " UUID "\n", "SYNTH_UUID=" UUID);
	check(sock, "extra variable", "change " UUID " A=1", "SYNTH_ARG_A=1");
	check(sock, "bad UUID refused", "change nonsense", NULL);
	check(sock, "unknown action refused", "bogus " UUID, NULL);
	printf("\n%s: %d failure(s)\n", failures ? "FAILED" : "ALL PASSED", failures);
	return failures ? 1 : 0;
}
