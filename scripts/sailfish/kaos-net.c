/* kaos-net: lets SailfishOS use Android's internet connection.
 *
 * 1. DNS: listens on 127.0.0.53 and passes each query to Android's resolver
 *    (/dev/socket/dnsproxyd), which follows Wi-Fi, mobile data and VPN changes.
 * 2. Answers as connman, so apps know whether the phone is online. Android
 *    stays in charge: nothing here can change a network.
 *
 * Ubuntu Touch uses only the first part (-DDNS_ONLY).
 *
 * gcc -O2 -Wall -o kaos-net kaos-net.c $(pkg-config --cflags dbus-1) -ldbus-1 -lpthread
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#ifndef DNS_ONLY
#include <dbus/dbus.h>
#endif
#include <ifaddrs.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/fsuid.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define LISTEN "127.0.0.53"
#define SERVICE "/net/connman/service/android"
#define APP_UID 100000

/* --- DNS --- */
static bool read_all(int fd, void *buf, size_t n) {
    for (size_t got = 0; got < n;) {
        ssize_t r = read(fd, (char *)buf + got, n - got);
        if (r <= 0) return false;
        got += r;
    }
    return true;
}

/* Returns the answer's length; when Android can't answer, a "server failure" reply */
static int resolve(const uint8_t *q, int len, uint8_t *ans, int size) {
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char cmd[1024] = "resnsend 0 0 ";
    int n = strlen(cmd), rc = -1;
    struct sockaddr_un a = {.sun_family = AF_UNIX, .sun_path = "/dev/socket/dnsproxyd"};
    struct timeval limit = {20, 0};
    if (len < 12 || (len + 2) / 3 * 4 + n >= (int)sizeof cmd) return -1;
    for (int i = 0; i < len; i += 3) {
        uint32_t v = q[i] << 16 | (i + 1 < len ? q[i + 1] << 8 : 0) | (i + 2 < len ? q[i + 2] : 0);
        cmd[n++] = abc[v >> 18]; cmd[n++] = abc[v >> 12 & 63];
        cmd[n++] = i + 1 < len ? abc[v >> 6 & 63] : '='; cmd[n++] = i + 2 < len ? abc[v & 63] : '=';
    }
    cmd[n++] = 0;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    uint32_t code, count;
    if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0 && send(fd, cmd, n, MSG_NOSIGNAL) == n &&
        read_all(fd, &code, 4) && (int32_t)ntohl(code) >= 0 && read_all(fd, &count, 4) &&
        (int)ntohl(count) <= size && read_all(fd, ans, ntohl(count))) rc = ntohl(count);
    close(fd);
    if (rc >= 12) return rc;
    memcpy(ans, q, len);
    ans[2] |= 0x80; ans[3] = 0x82;
    return len;
}

struct query { int fd, len; struct sockaddr_in from; uint8_t data[1500]; };

static void *answer_udp(void *p) {
    struct query *q = p;
    uint8_t ans[65536];
    int n = resolve(q->data, q->len, ans, sizeof ans);
    /* Clients that didn't announce EDNS accept 512 bytes; the flag makes them retry over TCP */
    if (n > 512 && !(q->data[10] | q->data[11])) { ans[2] |= 2; memset(ans + 6, 0, 6); n = q->len; memcpy(ans + 12, q->data + 12, n - 12); }
    if (n > 0) sendto(q->fd, ans, n, 0, (struct sockaddr *)&q->from, sizeof q->from);
    free(q);
    return NULL;
}

static void *answer_tcp(void *p) {
    int fd = (int)(intptr_t)p;
    struct timeval limit = {30, 0};
    uint8_t q[1500], ans[65538];
    uint16_t len;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    while (read_all(fd, &len, 2) && ntohs(len) <= sizeof q && read_all(fd, q, ntohs(len))) {
        int n = resolve(q, ntohs(len), ans + 2, 65535);
        if (n < 0) break;
        ans[0] = n >> 8; ans[1] = n;
        if (send(fd, ans, n + 2, MSG_NOSIGNAL) != n + 2) break;
    }
    close(fd);
    return NULL;
}

static void spawn(void *(*fn)(void *), void *arg) {
    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&a, 256 * 1024);
    if (pthread_create(&t, &a, fn, arg)) fprintf(stderr, "too many DNS queries at once\n");
}

static void *dns_loop(void *arg) {
    (void)arg;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53)};
    inet_pton(AF_INET, LISTEN, &a.sin_addr);
    int one = 1, udp = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), tcp = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    setsockopt(tcp, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(udp, (struct sockaddr *)&a, sizeof a) || bind(tcp, (struct sockaddr *)&a, sizeof a) || listen(tcp, 16)) { perror("DNS on " LISTEN); exit(1); }
    struct pollfd p[2] = {{udp, POLLIN, 0}, {tcp, POLLIN, 0}};
    while (poll(p, 2, -1) >= 0) {
        if (p[0].revents) {
            struct query *q = calloc(1, sizeof *q);
            socklen_t l = sizeof q->from;
            q->fd = udp;
            q->len = recvfrom(udp, q->data, sizeof q->data, 0, (struct sockaddr *)&q->from, &l);
            if (q->len > 0) spawn(answer_udp, q); else free(q);
        }
        if (p[1].revents) { int c = accept4(tcp, NULL, NULL, SOCK_CLOEXEC); if (c >= 0) spawn(answer_tcp, (void *)(intptr_t)c); }
    }
    return NULL;
}

#ifdef DNS_ONLY
int main(void) { dns_loop(NULL); return 1; }
#else
/* --- connman --- */
static DBusConnection *bus;
static struct { bool online; const char *type; char iface[IF_NAMESIZE], address[INET_ADDRSTRLEN]; uint8_t strength; } net, old;

/* Asks the kernel which way an app's traffic would leave; no packet is sent */
static void check_network(void) {
    memset(&net, 0, sizeof net);
    net.type = "wifi";
    setfsuid(APP_UID);
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    setfsuid(0);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(53)};
    socklen_t l = sizeof a;
    inet_pton(AF_INET, "8.8.8.8", &a.sin_addr);
    net.online = connect(fd, (struct sockaddr *)&a, sizeof a) == 0 && getsockname(fd, (struct sockaddr *)&a, &l) == 0;
    close(fd);
    if (!net.online) return;
    inet_ntop(AF_INET, &a.sin_addr, net.address, sizeof net.address);
    struct ifaddrs *all, *i;
    if (getifaddrs(&all) == 0) {
        for (i = all; i; i = i->ifa_next)
            if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && ((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr == a.sin_addr.s_addr)
                snprintf(net.iface, sizeof net.iface, "%s", i->ifa_name);
        freeifaddrs(all);
    }
    if (strstr(net.iface, "rmnet") || !strncmp(net.iface, "ccmni", 5)) net.type = "cellular";
    net.strength = 70;
}

static void put(DBusMessageIter *dict, const char *key, int type, const void *value) {
    DBusMessageIter e, v;
    char sig[2] = {type, 0};
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, sig, &v);
    dbus_message_iter_append_basic(&v, type, value);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(dict, &e);
}
static void put_s(DBusMessageIter *d, const char *k, const char *s) { put(d, k, DBUS_TYPE_STRING, &s); }
static void put_b(DBusMessageIter *d, const char *k, dbus_bool_t b) { put(d, k, DBUS_TYPE_BOOLEAN, &b); }
static void put_list(DBusMessageIter *d, const char *k, const char *s) {
    DBusMessageIter e, v, a;
    dbus_message_iter_open_container(d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &k);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "as", &v);
    dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "s", &a);
    if (s) dbus_message_iter_append_basic(&a, DBUS_TYPE_STRING, &s);
    dbus_message_iter_close_container(&v, &a);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(d, &e);
}

static const char *state(void) { return net.online ? "online" : "idle"; }
static void manager_properties(DBusMessageIter *d) { put_s(d, "State", state()); put_b(d, "OfflineMode", FALSE); put_b(d, "SessionMode", FALSE); }
static void clock_properties(DBusMessageIter *d) { put_s(d, "TimeUpdates", "auto"); put_s(d, "TimezoneUpdates", "auto"); put_list(d, "Timeservers", NULL); }
static void technology_properties(DBusMessageIter *d, const char *type) {
    put_s(d, "Name", strcmp(type, "wifi") ? "Cellular" : "WiFi");
    put_s(d, "Type", type);
    put_b(d, "Powered", net.online && !strcmp(net.type, type));
    put_b(d, "Connected", net.online && !strcmp(net.type, type));
    put_b(d, "Tethering", FALSE);
}
static void service_properties(DBusMessageIter *d) {
    DBusMessageIter e, v, a;
    const char *k = "IPv4";
    put_s(d, "Type", net.type); put_s(d, "State", state()); put_s(d, "Name", "Android");
    put_list(d, "Security", "none"); put(d, "Strength", DBUS_TYPE_BYTE, &net.strength);
    put_b(d, "Favorite", TRUE); put_b(d, "Saved", TRUE); put_b(d, "AutoConnect", TRUE); put_b(d, "Immutable", TRUE); put_b(d, "Available", TRUE);
    put_list(d, "Nameservers", LISTEN);
    dbus_message_iter_open_container(d, DBUS_TYPE_DICT_ENTRY, NULL, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &k);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "a{sv}", &v);
    dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "{sv}", &a);
    put_s(&a, "Method", "dhcp"); put_s(&a, "Address", net.address);
    dbus_message_iter_close_container(&v, &a);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(d, &e);
}

static void add_object(DBusMessageIter *list, const char *path, const char *technology) {
    DBusMessageIter s, d;
    dbus_message_iter_open_container(list, DBUS_TYPE_STRUCT, NULL, &s);
    dbus_message_iter_append_basic(&s, DBUS_TYPE_OBJECT_PATH, &path);
    dbus_message_iter_open_container(&s, DBUS_TYPE_ARRAY, "{sv}", &d);
    if (technology) technology_properties(&d, technology); else service_properties(&d);
    dbus_message_iter_close_container(&s, &d);
    dbus_message_iter_close_container(list, &s);
}
static void add_services(DBusMessageIter *i) {
    DBusMessageIter l;
    dbus_message_iter_open_container(i, DBUS_TYPE_ARRAY, "(oa{sv})", &l);
    if (net.online) add_object(&l, SERVICE, NULL);
    dbus_message_iter_close_container(i, &l);
}

static void changed(const char *path, const char *iface, const char *key, int type, const void *value) {
    DBusMessage *m = dbus_message_new_signal(path, iface, "PropertyChanged");
    DBusMessageIter i, v;
    char sig[2] = {type, 0};
    dbus_message_iter_init_append(m, &i);
    dbus_message_iter_append_basic(&i, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&i, DBUS_TYPE_VARIANT, sig, &v);
    dbus_message_iter_append_basic(&v, type, value);
    dbus_message_iter_close_container(&i, &v);
    dbus_connection_send(bus, m, NULL);
    dbus_message_unref(m);
}

static void announce(void) {
    old = net;
    check_network();
    if (net.online == old.online && !strcmp(net.type, old.type) && !strcmp(net.address, old.address)) return;
    printf(net.online ? "online through %s\n" : "offline\n", net.iface);
    fflush(stdout);
    const char *types[] = {"wifi", "cellular"}, *paths[] = {"/net/connman/technology/wifi", "/net/connman/technology/cellular"}, *s = state();
    for (int t = 0; t < 2; t++) {
        dbus_bool_t on = net.online && !strcmp(net.type, types[t]);
        changed(paths[t], "net.connman.Technology", "Powered", DBUS_TYPE_BOOLEAN, &on);
        changed(paths[t], "net.connman.Technology", "Connected", DBUS_TYPE_BOOLEAN, &on);
    }
    DBusMessage *m = dbus_message_new_signal("/", "net.connman.Manager", "ServicesChanged");
    DBusMessageIter i, gone;
    const char *path = SERVICE;
    dbus_message_iter_init_append(m, &i);
    add_services(&i);
    dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "o", &gone);
    if (!net.online) dbus_message_iter_append_basic(&gone, DBUS_TYPE_OBJECT_PATH, &path);
    dbus_message_iter_close_container(&i, &gone);
    dbus_connection_send(bus, m, NULL);
    dbus_message_unref(m);
    changed(SERVICE, "net.connman.Service", "State", DBUS_TYPE_STRING, &s);
    changed("/", "net.connman.Manager", "State", DBUS_TYPE_STRING, &s);
}

static DBusHandlerResult handle(DBusConnection *c, DBusMessage *m, void *data) {
    (void)data;
    if (dbus_message_get_type(m) != DBUS_MESSAGE_TYPE_METHOD_CALL) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    const char *iface = dbus_message_get_interface(m), *name = dbus_message_get_member(m), *path = dbus_message_get_path(m);
    if (!iface || strncmp(iface, "net.connman.", 12)) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    DBusMessage *r = dbus_message_new_method_return(m);
    DBusMessageIter i, l;
    dbus_message_iter_init_append(r, &i);
    if (!strcmp(name, "GetProperties")) {
        dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "{sv}", &l);
        if (!strcmp(iface, "net.connman.Clock")) clock_properties(&l);
        else if (strstr(path, "technology/")) technology_properties(&l, strrchr(path, '/') + 1);
        else if (strstr(path, "service/")) service_properties(&l);
        else manager_properties(&l);
        dbus_message_iter_close_container(&i, &l);
    } else if (!strcmp(name, "GetTechnologies")) {
        dbus_message_iter_open_container(&i, DBUS_TYPE_ARRAY, "(oa{sv})", &l);
        add_object(&l, "/net/connman/technology/wifi", "wifi");
        add_object(&l, "/net/connman/technology/cellular", "cellular");
        dbus_message_iter_close_container(&i, &l);
    } else if (!strcmp(name, "GetServices") || !strcmp(name, "GetSavedServices")) add_services(&i);
    else if (strcmp(name, "Scan") && strcmp(name, "RegisterAgent") && strcmp(name, "UnregisterAgent") &&
             strcmp(name, "RegisterCounter") && strcmp(name, "UnregisterCounter") && strcmp(name, "ResetCounters")) {
        dbus_message_unref(r);
        r = !strcmp(name, "Connect") && net.online ? dbus_message_new_error(m, "net.connman.Error.AlreadyConnected", "Already connected")
                                                   : dbus_message_new_error(m, "net.connman.Error.NotSupported", "Android manages the network");
    }
    if (!dbus_message_get_no_reply(m)) dbus_connection_send(c, r, NULL);
    dbus_message_unref(r);
    return DBUS_HANDLER_RESULT_HANDLED;
}

int main(void) {
    pthread_t t;
    DBusError e;
    int fd;
    if (pthread_create(&t, NULL, dns_loop, NULL)) return 1;
    dbus_threads_init_default();
    dbus_error_init(&e);
    bus = dbus_bus_get(DBUS_BUS_SYSTEM, &e);
    if (!bus) { fprintf(stderr, "no system bus: %s\n", e.message); return 1; }
    dbus_connection_add_filter(bus, handle, NULL, NULL);
    check_network();
    printf(net.online ? "online through %s\n" : "offline\n", net.iface);
    fflush(stdout);
    if (dbus_bus_request_name(bus, "net.connman", DBUS_NAME_FLAG_DO_NOT_QUEUE, &e) != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
        fprintf(stderr, "cannot answer as connman: %s\n", dbus_error_is_set(&e) ? e.message : "already taken");
        return 1;
    }
    struct sockaddr_nl a = {.nl_family = AF_NETLINK, .nl_groups = RTMGRP_LINK | RTMGRP_IPV4_IFADDR | RTMGRP_IPV4_ROUTE | RTMGRP_IPV4_RULE};
    int nl = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_ROUTE);
    if (bind(nl, (struct sockaddr *)&a, sizeof a)) perror("network change events");
    dbus_connection_get_unix_fd(bus, &fd);
    for (time_t due = 0;;) {
        while (dbus_connection_dispatch(bus) == DBUS_DISPATCH_DATA_REMAINS) {}
        dbus_connection_flush(bus);
        struct pollfd p[2] = {{fd, POLLIN, 0}, {nl, POLLIN, 0}};
        poll(p, 2, due ? 500 : 60000);
        if (p[1].revents) { char junk[8192]; while (recv(nl, junk, sizeof junk, 0) > 0) {} if (!due) due = time(NULL) + 1; }
        /* Changes come in bursts, so look once things have settled */
        if ((due && time(NULL) >= due) || (!due && !p[0].revents)) { due = 0; announce(); }
        if (!dbus_connection_read_write(bus, 0)) return 1;
    }
}
#endif
