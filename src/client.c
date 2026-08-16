#include "nebula.h"

#include <stdio.h>
#include <string.h>

static int send_all(
    socket_t fd,
    const char *data
) {
    size_t len =
        strlen(data);

    size_t sent = 0;

    while (sent < len) {
        int n =
            send(
                fd,
                data + sent,
                (int)(len - sent),
                0
            );

        if (n <= 0) {
            return -1;
        }

        sent += (size_t)n;
    }

    return 0;
}

int main(void) {
    if (
        nebula_platform_init()
        != 0
    ) {
        return 1;
    }

    socket_t fd =
        socket(
            AF_INET,
            SOCK_STREAM,
            IPPROTO_TCP
        );

    if (
        fd ==
        NEBULA_INVALID_SOCKET
    ) {
        fprintf(
            stderr,
            "socket() failed\n"
        );

        nebula_platform_cleanup();

        return 1;
    }

    struct sockaddr_in addr;

    memset(
        &addr,
        0,
        sizeof(addr)
    );

    addr.sin_family =
        AF_INET;

    addr.sin_port =
        htons(NEBULA_PORT);

    inet_pton(
        AF_INET,
        "127.0.0.1",
        &addr.sin_addr
    );

    if (
        connect(
            fd,
            (struct sockaddr *)&addr,
            sizeof(addr)
        ) < 0
    ) {
        fprintf(
            stderr,
            "connect() failed\n"
        );

        nebula_close_socket(fd);
        nebula_platform_cleanup();

        return 1;
    }

    char buffer[2048];

    int n =
        recv(
            fd,
            buffer,
            sizeof(buffer) - 1,
            0
        );

    if (n > 0) {
        buffer[n] = '\0';
        printf("%s", buffer);
    }

    const char *commands[] = {
        "PING\n",
        "STATUS\n",
        "SPAWN 100\n",
        "STREAM\n",
        "QUIT\n"
    };

    size_t count =
        sizeof(commands)
        / sizeof(commands[0]);

    for (
        size_t i = 0;
        i < count;
        ++i
    ) {
        if (
            send_all(
                fd,
                commands[i]
            ) != 0
        ) {
            break;
        }

        n =
            recv(
                fd,
                buffer,
                sizeof(buffer) - 1,
                0
            );

        if (n > 0) {
            buffer[n] = '\0';
            printf("%s", buffer);
        }
    }

    nebula_close_socket(
        fd
    );

    nebula_platform_cleanup();

    return 0;
}
