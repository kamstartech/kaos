/* kaos-ios-wifi: Wi-Fi for iOS started from the start menu, when Android's Java side is off.
 *
 *   kaos-ios-wifi DNS_FILE     stays running: joins a network saved in Android, gets an address, writes the DNS servers
 *
 * Reads Android's saved networks but never changes them. Passwords go straight to the phone's own
 * wpa_supplicant over its socket; they are not logged or written to a file, and iOS never gets them.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/if_packet.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <netinet/ip.h>
#include <netinet/udp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef STORE
#define STORE "/data/misc/apexdata/com.android.wifi/WifiConfigStore.xml"
#define CARD "wlan0"
#define GLOBAL_SOCKET "/dev/socket/wpa_wlan0"
#define SOCKET_DIR "/data/vendor/wifi/wpa/sockets"
#define START_WPA "start", "wpa_supplicant"
#define WIFI_ID 1010
#endif
#define WPA_CONFIG "/vendor/etc/wifi/wpa_supplicant.conf"
#define TABLE "1099"         /* our own routes; Android's rules start at 10000 */
#define RULE "9000"
#define CHECK_MS 2000
#define LOST_AFTER_MS 10000
#define SCAN_MS 15000        /* the phone's wpa_supplicant did not search again by itself */
#define MAX_NETWORKS 64

#define LOG(fmt, ...) fprintf(stderr, "kaos-ios-wifi: " fmt "\n", ##__VA_ARGS__)

enum { OPEN = 1 << 0, PSK = 1 << 2, SAE = 1 << 4, OWE = 1 << 6 };   /* 1 << Android's SECURITY_TYPE_ number */

struct lease { struct in_addr addr, gateway, server, dns[4]; int bits, dns_count; uint32_t seconds; };

static volatile sig_atomic_t stop;
static const char *dns_file;
static char own_socket[108];

static void on_signal(int s) { (void)s; stop = 1; }

static int64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_BOOTTIME, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static void wipe(void *p, size_t n) {
    volatile unsigned char *c = p;
    while (n--) *c++ = 0;
}

static int run(char *const argv[]) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        int null = open("/dev/null", O_RDWR | O_CLOEXEC);
        for (int i = 0; i < 3; i++) dup2(null, i);
        execvp(argv[0], argv);
        _exit(127);
    }
    int status;
    while (waitpid(pid, &status, 0) < 0) if (errno != EINTR) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
#define RUN(...) run((char *[]){ __VA_ARGS__, NULL })

/* --- wpa_supplicant's control sockets --- */

static int wpa_open(const char *path) {
    struct sockaddr_un me = { .sun_family = AF_UNIX }, to = { .sun_family = AF_UNIX };
    int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (s < 0) return -1;
    snprintf(me.sun_path, sizeof(me.sun_path), "%s", own_socket);
    snprintf(to.sun_path, sizeof(to.sun_path), "%s", path);
    unlink(me.sun_path);
    if (bind(s, (void *)&me, sizeof(me)) < 0) { LOG("%s: %s", me.sun_path, strerror(errno)); close(s); return -1; }
    /* wpa_supplicant answers as the user wifi */
    chmod(me.sun_path, 0660);
    if (chown(me.sun_path, 0, WIFI_ID) < 0) LOG("%s: %s", me.sun_path, strerror(errno));
    if (connect(s, (void *)&to, sizeof(to)) < 0) { close(s); return -1; }
    return s;
}

/* Sends one command; true when an answer came */
static bool wpa_ask(int s, const char *cmd, char *answer, size_t size) {
    char late[64];
    while (recv(s, late, sizeof(late), MSG_DONTWAIT) >= 0) ;
    if (send(s, cmd, strlen(cmd), 0) < 0) return false;
    struct pollfd p = { .fd = s, .events = POLLIN };
    if (poll(&p, 1, 5000) <= 0) return false;
    ssize_t n = recv(s, answer, size - 1, 0);
    if (n < 0) return false;
    answer[n] = 0;
    return true;
}

static bool __attribute__((format(printf, 2, 3))) wpa_ok(int s, const char *fmt, ...) {
    char cmd[512], answer[64];
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(cmd, sizeof(cmd), fmt, a);
    va_end(a);
    bool ok = n > 0 && n < (int)sizeof(cmd) && wpa_ask(s, cmd, answer, sizeof(answer)) && !strncmp(answer, "OK", 2);
    wipe(cmd, sizeof(cmd));
    return ok;
}

/* --- Android's saved networks --- */

/* The text of <... name="NAME">text< or the value of name="NAME" value="..."; false when it is not there */
static bool field(const char *from, const char *end, const char *name, char *out, size_t size) {
    char key[64];
    int n = snprintf(key, sizeof(key), "name=\"%s\"", name);
    const char *p = memmem(from, end - from, key, n);
    if (!p) return false;
    p += n;
    char until = '<';
    if (!strncmp(p, " value=\"", 8)) { p += 8; until = '"'; }
    else if (*p == '>') p++;
    else return false;
    size_t used = 0;
    static const struct { const char *code; char c; } codes[] = { { "&quot;", '"' }, { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&apos;", '\'' } };
    while (p < end && *p != until) {
        char c = *p;
        size_t skip = 1;
        if (c == '&') {
            for (size_t i = 0; i < sizeof(codes) / sizeof(*codes); i++)
                if (!strncmp(p, codes[i].code, strlen(codes[i].code))) { c = codes[i].c; skip = strlen(codes[i].code); break; }
            if (skip == 1 && p[1] == '#') {
                char *stop_at;
                long v = p[2] == 'x' ? strtol(p + 3, &stop_at, 16) : strtol(p + 2, &stop_at, 10);
                if (*stop_at != ';' || v < 1 || v > 127) return false;
                c = v; skip = stop_at + 1 - p;
            }
        }
        if (used + 1 >= size) return false;
        out[used++] = c;
        p += skip;
    }
    out[used] = 0;
    return p < end;
}

static bool flag(const char *from, const char *end, const char *name, bool otherwise) {
    char v[8];
    return field(from, end, name, v, sizeof(v)) ? !strcmp(v, "true") : otherwise;
}

static bool is_hex(const char *s, size_t n) { return strlen(s) == n && strspn(s, "0123456789abcdefABCDEF") == n; }

/* Gives one saved network to wpa_supplicant */
static bool add_network(int s, const char *from, const char *end) {
    char ssid[200], hex[65] = "", key[200] = "", answer[32], v[8];
    unsigned kinds = 0;
    if (!flag(from, end, "AutoJoinEnabled", true) || flag(from, end, "IsRestricted", false)) return false;
    if (!field(from, end, "SSID", ssid, sizeof(ssid))) return false;
    size_t n = strlen(ssid);
    if (n >= 3 && ssid[0] == '"' && ssid[n - 1] == '"' && n - 2 <= 32)
        for (size_t i = 1; i < n - 1; i++) sprintf(hex + 2 * (i - 1), "%02x", (unsigned char)ssid[i]);
    else if (n >= 2 && n <= 64 && n % 2 == 0 && is_hex(ssid, n)) strcpy(hex, ssid);
    else return false;
    for (const char *p = from; (p = memmem(p, end - p, "<SecurityParams>", 16)); p += 16) {
        const char *last = memmem(p, end - p, "</SecurityParams>", 17);
        if (!last) break;
        if (field(p, last, "SecurityType", v, sizeof(v)) && flag(p, last, "IsEnabled", true)) {
            int t = atoi(v);
            if (t >= 0 && t < 31) kinds |= 1u << t;
        }
    }
    const char *management;
    int pmf = 1;
    if (kinds & (PSK | SAE)) {
        management = !(kinds & SAE) ? "WPA-PSK" : kinds & PSK ? "WPA-PSK SAE" : "SAE";
        if (!(kinds & PSK)) pmf = 2;
        n = field(from, end, "PreSharedKey", key, sizeof(key)) ? strlen(key) : 0;
        bool words = n >= 3 && key[0] == '"' && key[n - 1] == '"' && !strpbrk(key, "\r\n");
        if (!words && !((kinds & PSK) && is_hex(key, 64))) { wipe(key, sizeof(key)); return false; }
    } else if (kinds & OPEN) management = "NONE";
    else if (kinds & OWE) { management = "OWE"; pmf = 2; }
    else return false;                                  /* work and school networks, WEP */

    if (!wpa_ask(s, "ADD_NETWORK", answer, sizeof(answer)) || answer[0] < '0' || answer[0] > '9') { wipe(key, sizeof(key)); return false; }
    int id = atoi(answer);
    bool ok = wpa_ok(s, "SET_NETWORK %d ssid %s", id, hex) && wpa_ok(s, "SET_NETWORK %d key_mgmt %s", id, management)
        && wpa_ok(s, "SET_NETWORK %d ieee80211w %d", id, pmf) && (!key[0] || wpa_ok(s, "SET_NETWORK %d psk %s", id, key))
        && wpa_ok(s, "SET_NETWORK %d scan_ssid %d", id, flag(from, end, "HiddenSSID", false))
        && wpa_ok(s, "SET_NETWORK %d priority %d", id, flag(from, end, "IsMostRecentlyConnected", false) ? 2 : key[0] ? 1 : 0)
        && wpa_ok(s, "ENABLE_NETWORK %d no-connect", id);
    wipe(key, sizeof(key));
    if (!ok) wpa_ok(s, "REMOVE_NETWORK %d", id);
    return ok;
}

static int add_saved_networks(int s) {
    struct stat st;
    int added = 0, found = 0, fd = open(STORE, O_RDONLY | O_CLOEXEC);
    if (fd < 0 || fstat(fd, &st) < 0 || st.st_size > 16 << 20) { LOG("%s: %s", STORE, strerror(errno)); if (fd >= 0) close(fd); return 0; }
    char *text = malloc(st.st_size + 1);
    ssize_t size = 0, n;
    while (text && size < st.st_size && (n = read(fd, text + size, st.st_size - size)) > 0) size += n;
    close(fd);
    if (!text) return 0;
    text[size] = 0;
    for (char *p = text, *end; found < MAX_NETWORKS && (p = strstr(p, "<Network>")) && (end = strstr(p, "</Network>")); p = end) {
        found++;
        added += add_network(s, p, end);
    }
    wipe(text, size);
    free(text);
    LOG("%d of %d saved networks can be used", added, found);
    return added;
}

/* --- Internet address (DHCP, RFC 2131) --- */

struct dhcp { uint8_t op, htype, hlen, hops; uint32_t xid; uint16_t secs, flags; uint32_t ciaddr, yiaddr, siaddr, giaddr;
              uint8_t chaddr[16], sname[64], file[128]; uint32_t cookie; uint8_t options[312]; } __attribute__((packed));
struct packet { struct iphdr ip; struct udphdr udp; struct dhcp dhcp; } __attribute__((packed));
enum { DISCOVER = 1, OFFER, REQUEST, ACK = 5, NAK };

static uint16_t checksum(const void *data, size_t n) {
    const uint8_t *p = data;
    uint32_t sum = 0;
    for (size_t i = 0; i + 1 < n; i += 2) sum += p[i] << 8 | p[i + 1];
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return htons(~sum);
}

static void dhcp_send(int s, int index, const uint8_t *mac, uint32_t xid, int type, const struct lease *l) {
    struct packet p;
    memset(&p, 0, sizeof(p));
    p.dhcp.op = 1; p.dhcp.htype = 1; p.dhcp.hlen = 6;
    p.dhcp.xid = xid;
    memcpy(p.dhcp.chaddr, mac, 6);
    p.dhcp.cookie = htonl(0x63825363);
    uint8_t *o = p.dhcp.options;
    *o++ = 53; *o++ = 1; *o++ = type;
    if (type == REQUEST) {
        *o++ = 50; *o++ = 4; memcpy(o, &l->addr, 4); o += 4;
        if (l->server.s_addr) { *o++ = 54; *o++ = 4; memcpy(o, &l->server, 4); o += 4; }
    }
    *o++ = 55; *o++ = 4; *o++ = 1; *o++ = 3; *o++ = 6; *o++ = 51;
    *o++ = 255;
    p.udp.source = htons(68); p.udp.dest = htons(67);
    p.udp.len = htons(sizeof(p) - sizeof(p.ip));
    p.ip.version = 4; p.ip.ihl = 5; p.ip.ttl = 64; p.ip.protocol = IPPROTO_UDP;
    p.ip.tot_len = htons(sizeof(p));
    p.ip.daddr = INADDR_BROADCAST;
    p.ip.check = checksum(&p.ip, sizeof(p.ip));
    struct sockaddr_ll to = { .sll_family = AF_PACKET, .sll_protocol = htons(ETH_P_IP), .sll_ifindex = index, .sll_halen = 6 };
    memset(to.sll_addr, 0xff, 6);
    if (sendto(s, &p, sizeof(p), 0, (void *)&to, sizeof(to)) < 0) LOG("could not ask for an address: %s", strerror(errno));
}

/* The kind of a valid answer to us, 0 for anything else */
static int dhcp_read(const uint8_t *data, ssize_t size, const uint8_t *mac, uint32_t xid, struct lease *l) {
    const struct iphdr *ip = (const void *)data;
    if (size < (ssize_t)sizeof(*ip) || ip->version != 4 || ip->ihl < 5 || ip->protocol != IPPROTO_UDP) return 0;
    size_t head = ip->ihl * 4 + sizeof(struct udphdr), fixed = offsetof(struct dhcp, options);
    if (ntohs(ip->tot_len) < size) size = ntohs(ip->tot_len);
    if (size < (ssize_t)(head + fixed)) return 0;
    const struct udphdr *udp = (const void *)(data + ip->ihl * 4);
    const struct dhcp *d = (const void *)(data + head);
    if (udp->dest != htons(68) || d->op != 2 || d->xid != xid || memcmp(d->chaddr, mac, 6) || d->cookie != htonl(0x63825363)) return 0;
    int type = 0;
    memset(l, 0, sizeof(*l));
    l->addr.s_addr = d->yiaddr;
    l->bits = 24; l->seconds = 3600;
    const uint8_t *o = d->options, *end = data + size;
    while (o < end && *o != 255) {
        if (*o == 0) { o++; continue; }
        if (o + 2 > end || o + 2 + o[1] > end) break;
        int n = o[1];
        uint32_t v = 0;
        if (n >= 4) memcpy(&v, o + 2, 4);
        switch (*o) {
            case 53: if (n == 1) type = o[2]; break;
            case 54: if (n == 4) l->server.s_addr = v; break;
            case 1: if (n == 4) l->bits = __builtin_popcount(v); break;
            case 3: if (n >= 4) l->gateway.s_addr = v; break;
            case 51: if (n == 4) l->seconds = ntohl(v); break;
            case 6: for (int i = 0; i + 4 <= n && l->dns_count < 4; i += 4) memcpy(&l->dns[l->dns_count++], o + 2 + i, 4); break;
        }
        o += 2 + n;
    }
    return type;
}

/* Gets a lease, or renews *l when it has an address; true when the router agreed */
static bool dhcp(struct lease *l) {
    struct ifreq r = { 0 };
    uint32_t xid;
    int s = socket(AF_PACKET, SOCK_DGRAM | SOCK_CLOEXEC, htons(ETH_P_IP)), index = if_nametoindex(CARD);
    snprintf(r.ifr_name, sizeof(r.ifr_name), CARD);
    struct sockaddr_ll me = { .sll_family = AF_PACKET, .sll_protocol = htons(ETH_P_IP), .sll_ifindex = index };
    if (s < 0 || !index || ioctl(s, SIOCGIFHWADDR, &r) < 0 || bind(s, (void *)&me, sizeof(me)) < 0 || getrandom(&xid, 4, 0) != 4) {
        LOG("no address: %s", strerror(errno));
        if (s >= 0) close(s);
        return false;
    }
    uint8_t mac[6], data[2048];
    memcpy(mac, r.ifr_hwaddr.sa_data, 6);
    struct lease want = *l, got;
    want.server.s_addr = 0;                             /* a renewal must not name the server */
    int asking = want.addr.s_addr ? REQUEST : DISCOVER, wait = 1000, tries = 0;
    bool done = false;
    while (!stop && !done && tries < 5) {
        dhcp_send(s, index, mac, xid, asking, &want);
        int64_t until = now_ms() + wait, left;
        bool next = false;
        while (!stop && !done && !next && (left = until - now_ms()) > 0) {
            struct pollfd p = { .fd = s, .events = POLLIN };
            if (poll(&p, 1, left) <= 0) continue;
            ssize_t n = recv(s, data, sizeof(data), 0);
            int type = n > 0 ? dhcp_read(data, n, mac, xid, &got) : 0;
            if (asking == DISCOVER && type == OFFER && got.addr.s_addr) { want = got; asking = REQUEST; tries = -1; wait = 500; next = true; }
            else if (asking == REQUEST && type == ACK && got.addr.s_addr) { *l = got; done = true; }
            else if (asking == REQUEST && type == NAK) { memset(&want, 0, sizeof(want)); asking = DISCOVER; tries = -1; wait = 500; next = true; }
        }
        tries++;
        if (wait < 8000) wait *= 2;
    }
    close(s);
    return done;
}

static void go_offline(void) {
    unlink(dns_file);
    while (RUN("ip", "-4", "rule", "del", "pref", RULE) == 0) ;
    RUN("ip", "-4", "route", "flush", "table", TABLE);
    RUN("ip", "-4", "addr", "flush", "dev", CARD);
}

static bool go_online(const struct lease *l) {
    char addr[32], net[32], gateway[16], from[16], temp[256];
    struct in_addr n = { .s_addr = l->addr.s_addr & (l->bits ? htonl(~0u << (32 - l->bits)) : 0) };
    inet_ntop(AF_INET, &l->addr, from, sizeof(from));
    inet_ntop(AF_INET, &l->gateway, gateway, sizeof(gateway));
    snprintf(addr, sizeof(addr), "%s/%d", from, l->bits);
    inet_ntop(AF_INET, &n, net, 16);
    snprintf(net + strlen(net), 8, "/%d", l->bits);
    snprintf(temp, sizeof(temp), "%s.tmp", dns_file);
    unlink(temp);
    int fd = open(temp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
    FILE *f = fd < 0 ? NULL : fdopen(fd, "w");
    if (!f) { LOG("%s: %s", temp, strerror(errno)); return false; }
    for (int i = 0; i < l->dns_count; i++) { char d[16]; fprintf(f, "%s\n", inet_ntop(AF_INET, &l->dns[i], d, sizeof(d))); }
    /* Before the routes: kaos-ios reads it when it sees a new route */
    if (fclose(f) || rename(temp, dns_file)) return false;
    return RUN("ip", "-4", "addr", "replace", addr, "dev", CARD) == 0
        && RUN("ip", "-4", "route", "replace", net, "dev", CARD, "src", from, "table", TABLE) == 0
        && (!l->gateway.s_addr || RUN("ip", "-4", "route", "replace", "default", "via", gateway, "dev", CARD, "src", from, "table", TABLE) == 0)
        && RUN("ip", "-4", "rule", "add", "pref", RULE, "lookup", TABLE) == 0;
}

/* --- */

/* Starts wpa_supplicant if needed and gives it the saved networks; the socket for our card, or -1 */
static int start_wifi(void) {
    int s = -1;
    /* The card appears some seconds after the start, when its firmware is ready */
    for (int i = 0; i < 300 && !stop && !if_nametoindex(CARD); i++) usleep(100000);
    for (int i = 0; i < 50 && !stop && s < 0; i++) {
        if (i % 25 == 0) RUN(START_WPA);
        usleep(200000);
        s = wpa_open(GLOBAL_SOCKET);
        char answer[16];
        if (s >= 0 && !(wpa_ask(s, "PING", answer, sizeof(answer)) && !strncmp(answer, "PONG", 4))) { close(s); s = -1; }
    }
    if (s < 0) { LOG("the phone's Wi-Fi program does not answer"); return -1; }
    /* Its settings file can not be written, so nothing we send is ever saved */
    wpa_ok(s, "INTERFACE_REMOVE " CARD);
    bool ok = wpa_ok(s, "INTERFACE_ADD " CARD "\t" WPA_CONFIG "\tnl80211\t" SOCKET_DIR);
    close(s);
    if (!ok) { LOG("could not turn on Wi-Fi"); return -1; }
    s = wpa_open(SOCKET_DIR "/" CARD);
    if (s < 0) { LOG("no answer from the Wi-Fi card"); return -1; }
    if (!wpa_ok(s, "SCAN_INTERVAL 15")) LOG("could not set how often to look for networks");
    /* as in Android: without it the kernel leaves the network before each sleep, and that stops the sleep */
    if (!wpa_ok(s, "SET wowlan_triggers magic_pkt")) LOG("could not keep Wi-Fi connected during sleep");
    if (!add_saved_networks(s) || !wpa_ok(s, "RECONNECT")) { close(s); return -1; }
    return s;
}

/* 2 joined, 1 busy joining, 0 not joined, -1 no answer; joined_to tells one access point from another */
static int joined(int s, char *joined_to, size_t size) {
    char answer[4096];
    if (!wpa_ask(s, "STATUS", answer, sizeof(answer))) return -1;
    char *state = strstr(answer, "wpa_state=COMPLETED"), *id = strstr(answer, "\nid=");
    if (!state || !id) return !strstr(answer, "wpa_state=DISCONNECTED") && !strstr(answer, "wpa_state=INACTIVE");
    snprintf(joined_to, size, "%.*s", (int)strcspn(id + 4, "\n"), id + 4);
    return 2;
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s DNS_FILE\n", argv[0]); return 2; }
    dns_file = argv[1];
    snprintf(own_socket, sizeof(own_socket), SOCKET_DIR "/kaos-ios-%d", getpid());
    struct sigaction a = { .sa_handler = on_signal };
    sigaction(SIGTERM, &a, NULL); sigaction(SIGINT, &a, NULL);
    signal(SIGPIPE, SIG_IGN);
    go_offline();
    int s = -1, failed = 0;
    struct lease l = { 0 };
    char network[16] = "", seen[16];
    int64_t renew = 0, end = 0, lost = 0, searched = 0;
    while (!stop) {
        if (s < 0 && (s = start_wifi()) < 0) {
            for (int i = 0; i < 5 && !stop; i++) sleep(1);
            continue;
        }
        int state = joined(s, seen, sizeof(seen));
        int64_t t = now_ms();
        failed = state < 0 ? failed + 1 : 0;
        if (failed >= 3) { LOG("the phone's Wi-Fi program stopped answering, starting it again"); close(s); s = -1; failed = 0; }
        if (state == 0 && t - searched >= SCAN_MS) { wpa_ok(s, "SCAN"); searched = t; }
        if (state == 2) {
            lost = 0;
            if (l.addr.s_addr && strcmp(seen, network)) { go_offline(); memset(&l, 0, sizeof(l)); }
            if (!l.addr.s_addr || t >= renew) {
                struct in_addr before = l.addr;
                struct lease fresh = l;
                if (dhcp(&fresh)) {
                    bool same = before.s_addr == fresh.addr.s_addr && l.gateway.s_addr == fresh.gateway.s_addr && l.bits == fresh.bits
                        && l.dns_count == fresh.dns_count && !memcmp(l.dns, fresh.dns, sizeof(l.dns));
                    if (before.s_addr && !same) go_offline();
                    if (!same && !go_online(&fresh)) { LOG("could not set the address"); go_offline(); memset(&l, 0, sizeof(l)); }
                    else {
                        if (!before.s_addr) LOG("online, %d DNS servers, address for %u s", fresh.dns_count, fresh.seconds);
                        l = fresh;
                        strcpy(network, seen);
                        t = now_ms();
                        renew = t + (fresh.seconds < 60 ? 60 : fresh.seconds) * 500LL;
                        end = t + (int64_t)fresh.seconds * 1000;
                    }
                } else if (before.s_addr && now_ms() >= end) { LOG("the address ran out"); go_offline(); memset(&l, 0, sizeof(l)); }
                else if (before.s_addr) renew = now_ms() + 60000;
                else LOG("the network gave no address, trying again");
            }
        } else if (l.addr.s_addr) {
            if (!lost) lost = t;
            else if (t - lost >= LOST_AFTER_MS) { LOG("connection lost"); go_offline(); memset(&l, 0, sizeof(l)); lost = 0; }
        }
        poll(NULL, 0, CHECK_MS);
    }
    go_offline();
    if (s >= 0) { wpa_ok(s, "DISCONNECT"); close(s); }
    unlink(own_socket);
    return 0;
}
