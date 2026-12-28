/* kaos-dropcaps: gives up rights over things Android owns, for good, then runs a command.
 * systemd's own CapabilityBoundingSet= would also change a kernel-wide setting. */
#include <linux/capability.h>
#include <stdio.h>
#include <sys/prctl.h>
#include <unistd.h>

int main(int argc, char **argv) {
    static const int drop[] = {CAP_NET_ADMIN, CAP_SYS_TIME, CAP_SYS_MODULE, CAP_SYS_RAWIO, CAP_SYSLOG, CAP_AUDIT_CONTROL,
                               CAP_MAC_ADMIN, CAP_MAC_OVERRIDE, CAP_SYS_TTY_CONFIG, CAP_WAKE_ALARM, CAP_BLOCK_SUSPEND};
    if (argc < 2) return 2;
    for (unsigned i = 0; i < sizeof drop / sizeof *drop; i++)
        if (prctl(PR_CAPBSET_DROP, drop[i], 0, 0, 0)) { perror("kaos-dropcaps"); return 1; }
    execv(argv[1], argv + 1);
    perror(argv[1]);
    return 1;
}
