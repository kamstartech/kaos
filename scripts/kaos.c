#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

/* kaos: client for the kaos-rootd service */

#define ROOT_SOCKET "/dev/kaos/root.sock"

int main(int argc, char *argv[]) {
    int sock;
    struct sockaddr_un server = { .sun_family = AF_UNIX, .sun_path = ROOT_SOCKET };
    char buffer[4096];
    char command[4096] = {0};

    if (argc == 1) {
        snprintf(command, sizeof(command), "runcon u:r:su:s0 /system/bin/kaos-starter start\n");
    } else {
        strcat(command, "runcon u:r:su:s0 ");
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "-c") == 0) continue;
            strcat(command, argv[i]);
            strcat(command, " ");
        }
        strcat(command, "\n");
    }

    sock = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock == -1) {
        perror("socket");
        return 1;
    }

    if (connect(sock, (struct sockaddr *)&server, sizeof(server)) < 0) {
        fprintf(stderr, "[kaos] Error: root service not running (%s)\n", ROOT_SOCKET);
        return 1;
    }

    if (send(sock, command, strlen(command), 0) < 0) {
        perror("send");
        return 1;
    }
    shutdown(sock, SHUT_WR); /* no more commands, so the shell exits when this one is done */

    int n;
    while ((n = recv(sock, buffer, sizeof(buffer)-1, 0)) > 0) {
        buffer[n] = '\0';
        printf("%s", buffer);
    }

    close(sock);
    return 0;
}
