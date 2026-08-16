#include "nebula.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <signal.h>
#endif

static int socket_error(void) {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

static void shutdown_socket(socket_t fd) {
#ifdef _WIN32
    shutdown(fd, SD_BOTH);
#else
    shutdown(fd, SHUT_RDWR);
#endif
}

static int send_text(
    server_t *s,
    socket_t fd,
    const char *text
) {
    size_t len = strlen(text);
    size_t sent = 0;

    while (sent < len) {
        int n = send(
            fd,
            text + sent,
            (int)(len - sent),
            0
        );

        if (n <= 0) {
            return -1;
        }

        sent += (size_t)n;

        atomic_fetch_add(
            &s->metrics.bytes_out,
            (uint64_t)n
        );
    }

    return 0;
}

static void handle_command(
    server_t *s,
    socket_t fd,
    uint32_t client_id,
    uint32_t worker_id,
    const char *line
) {
    atomic_fetch_add(
        &s->metrics.commands,
        1
    );

    telemetry_push(
        &s->telemetry,
        EVENT_COMMAND,
        worker_id,
        client_id,
        line
    );

    if (strcmp(line, "PING") == 0) {
        send_text(s, fd, "PONG\n");
        return;
    }

    if (strcmp(line, "STATUS") == 0) {
        char out[512];

        snprintf(
            out,
            sizeof(out),
            "connections=%llu commands=%llu "
            "work=%llu errors=%llu workers=%zu\n",

            (unsigned long long)
                atomic_load(&s->metrics.connections),

            (unsigned long long)
                atomic_load(&s->metrics.commands),

            (unsigned long long)
                atomic_load(&s->metrics.work_units),

            (unsigned long long)
                atomic_load(&s->metrics.errors),

            s->worker_count
        );

        send_text(s, fd, out);
        return;
    }

    if (
        strcmp(line, "SPAWN") == 0 ||
        strncmp(line, "SPAWN ", 6) == 0
    ) {
        unsigned long n = 1;

        if (strncmp(line, "SPAWN ", 6) == 0) {
            char *end = NULL;

            n = strtoul(
                line + 6,
                &end,
                10
            );

            if (end == line + 6 || *end != '\0') {
                send_text(
                    s,
                    fd,
                    "ERR invalid number\n"
                );
                return;
            }

            if (n > 100000) {
                n = 100000;
            }
        }

        atomic_fetch_add(
            &s->metrics.work_units,
            (uint64_t)n
        );

        char out[128];

        snprintf(
            out,
            sizeof(out),
            "spawned=%lu\n",
            n
        );

        telemetry_push(
            &s->telemetry,
            EVENT_WORK,
            worker_id,
            client_id,
            "work units spawned"
        );

        send_text(s, fd, out);
        return;
    }

    if (strcmp(line, "STREAM") == 0) {
        telemetry_event_t events[8];

        size_t n =
            telemetry_snapshot(
                &s->telemetry,
                events,
                8
            );

        char out[1024];
        size_t used = 0;

        for (size_t i = 0;
             i < n && used + 120 < sizeof(out);
             ++i) {

            int written = snprintf(
                out + used,
                sizeof(out) - used,
                "#%llu w%u c%u %s\n",

                (unsigned long long)
                    events[i].sequence,

                events[i].worker_id,
                events[i].client_id,
                events[i].message
            );

            if (written > 0) {
                used += (size_t)written;
            }
        }

        send_text(
            s,
            fd,
            used ? out : "no events\n"
        );

        return;
    }

    if (strcmp(line, "QUIT") == 0) {
        send_text(s, fd, "BYE\n");
        return;
    }

    atomic_fetch_add(
        &s->metrics.errors,
        1
    );

    telemetry_push(
        &s->telemetry,
        EVENT_ERROR,
        worker_id,
        client_id,
        "unknown command"
    );

    send_text(
        s,
        fd,
        "ERR unknown command\n"
    );
}

static void serve_client(
    server_t *s,
    client_job_t job,
    uint32_t worker_id
) {
    char buffer[NEBULA_MAX_LINE];
    size_t used = 0;

    atomic_fetch_add(
        &s->metrics.connections,
        1
    );

    telemetry_push(
        &s->telemetry,
        EVENT_CONNECT,
        worker_id,
        job.id,
        "client connected"
    );

    send_text(
        s,
        job.fd,
        "NEBULA/1.0 READY\n"
    );

    for (;;) {
        char ch;

        int n = recv(
            job.fd,
            &ch,
            1,
            0
        );

        if (n == 0) {
            break;
        }

        if (n < 0) {
            break;
        }

        atomic_fetch_add(
            &s->metrics.bytes_in,
            1
        );

        if (ch == '\r') {
            continue;
        }

        if (ch == '\n') {
            buffer[used] = '\0';

            if (used > 0) {
                handle_command(
                    s,
                    job.fd,
                    job.id,
                    worker_id,
                    buffer
                );
            }

            if (
                strcmp(
                    buffer,
                    "QUIT"
                ) == 0
            ) {
                break;
            }

            used = 0;
            continue;
        }

        if (
            used + 1 <
            sizeof(buffer)
        ) {
            buffer[used++] = ch;
        } else {
            atomic_fetch_add(
                &s->metrics.errors,
                1
            );

            send_text(
                s,
                job.fd,
                "ERR line too long\n"
            );

            used = 0;
        }
    }

    shutdown_socket(job.fd);
    nebula_close_socket(job.fd);

    telemetry_push(
        &s->telemetry,
        EVENT_DISCONNECT,
        worker_id,
        job.id,
        "client disconnected"
    );
}

static void *worker_main(void *arg) {
    worker_context_t *ctx =
        (worker_context_t *)arg;

    server_t *s = ctx->server;
    uint32_t worker_id = ctx->id;

    free(ctx);

    client_job_t job;

    while (
        queue_pop(
            &s->queue,
            &job,
            &s->running
        ) == 0
    ) {
        serve_client(
            s,
            job,
            worker_id
        );
    }

    return NULL;
}

int server_start(server_t *s) {
    memset(
        s,
        0,
        sizeof(*s)
    );

    s->worker_count =
        NEBULA_WORKERS;

    atomic_init(
        &s->running,
        true
    );

    atomic_init(
        &s->next_client_id,
        1
    );

    metrics_init(
        &s->metrics
    );

    telemetry_init(
        &s->telemetry
    );

    queue_init(
        &s->queue
    );

    s->listen_fd =
        socket(
            AF_INET,
            SOCK_STREAM,
            IPPROTO_TCP
        );

    if (
        s->listen_fd ==
        NEBULA_INVALID_SOCKET
    ) {
        fprintf(
            stderr,
            "socket() failed: %d\n",
            socket_error()
        );

        return -1;
    }

    int yes = 1;

#ifdef _WIN32
    setsockopt(
        s->listen_fd,
        SOL_SOCKET,
        SO_REUSEADDR,
        (const char *)&yes,
        sizeof(yes)
    );
#else
    setsockopt(
        s->listen_fd,
        SOL_SOCKET,
        SO_REUSEADDR,
        &yes,
        sizeof(yes)
    );
#endif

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

    addr.sin_addr.s_addr =
        htonl(INADDR_LOOPBACK);

    if (
        bind(
            s->listen_fd,
            (struct sockaddr *)&addr,
            sizeof(addr)
        ) < 0
    ) {
        fprintf(
            stderr,
            "bind() failed: %d\n",
            socket_error()
        );

        nebula_close_socket(
            s->listen_fd
        );

        return -1;
    }

    if (
        listen(
            s->listen_fd,
            NEBULA_BACKLOG
        ) < 0
    ) {
        fprintf(
            stderr,
            "listen() failed: %d\n",
            socket_error()
        );

        nebula_close_socket(
            s->listen_fd
        );

        return -1;
    }

    for (
        size_t i = 0;
        i < s->worker_count;
        ++i
    ) {
        worker_context_t *ctx =
            malloc(sizeof(*ctx));

        if (!ctx) {
            atomic_store(
                &s->running,
                false
            );

            return -1;
        }

        ctx->server = s;
        ctx->id = (uint32_t)i;

        if (
            pthread_create(
                &s->workers[i],
                NULL,
                worker_main,
                ctx
            ) != 0
        ) {
            free(ctx);

            atomic_store(
                &s->running,
                false
            );

            return -1;
        }
    }

    return 0;
}

void server_stop(server_t *s) {
    bool was_running =
        atomic_exchange(
            &s->running,
            false
        );

    if (!was_running) {
        return;
    }

    shutdown_socket(
        s->listen_fd
    );

    nebula_close_socket(
        s->listen_fd
    );

    pthread_mutex_lock(
        &s->queue.lock
    );

    pthread_cond_broadcast(
        &s->queue.not_empty
    );

    pthread_cond_broadcast(
        &s->queue.not_full
    );

    pthread_mutex_unlock(
        &s->queue.lock
    );

    for (
        size_t i = 0;
        i < s->worker_count;
        ++i
    ) {
        pthread_join(
            s->workers[i],
            NULL
        );
    }

    queue_destroy(
        &s->queue
    );

    telemetry_destroy(
        &s->telemetry
    );
}

void server_run(server_t *s) {
    while (
        atomic_load(&s->running)
    ) {
        struct sockaddr_in client_addr;

#ifdef _WIN32
        int len =
            sizeof(client_addr);
#else
        socklen_t len =
            sizeof(client_addr);
#endif

        socket_t fd =
            accept(
                s->listen_fd,
                (struct sockaddr *)&client_addr,
                &len
            );

        if (
            fd ==
            NEBULA_INVALID_SOCKET
        ) {
            if (
                atomic_load(
                    &s->running
                )
            ) {
                atomic_fetch_add(
                    &s->metrics.errors,
                    1
                );
            }

            break;
        }

        client_job_t job;

        job.fd = fd;

        job.id =
            atomic_fetch_add(
                &s->next_client_id,
                1
            );

        if (
            queue_push(
                &s->queue,
                job,
                &s->running
            ) != 0
        ) {
            shutdown_socket(fd);
            nebula_close_socket(fd);
            break;
        }
    }
}
