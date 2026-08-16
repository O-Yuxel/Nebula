#include "nebula.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static server_t *global_server = NULL;

static void stop_server(void) {
    if (global_server) {
        atomic_store(
            &global_server->running,
            false
        );

        shutdown(
            global_server->listen_fd,
#ifdef _WIN32
            SD_BOTH
#else
            SHUT_RDWR
#endif
        );
    }
}

#ifdef _WIN32
static BOOL WINAPI console_handler(
    DWORD signal
) {
    if (
        signal == CTRL_C_EVENT ||
        signal == CTRL_BREAK_EVENT ||
        signal == CTRL_CLOSE_EVENT
    ) {
        stop_server();
        return TRUE;
    }

    return FALSE;
}
#else
#include <signal.h>

static void signal_handler(
    int signal
) {
    (void)signal;
    stop_server();
}
#endif

static int self_test(void) {
    telemetry_ring_t ring;

    telemetry_init(
        &ring
    );

    for (
        int i = 0;
        i < 300;
        ++i
    ) {
        telemetry_push(
            &ring,
            EVENT_WORK,
            1,
            2,
            "self-test"
        );
    }

    telemetry_event_t events[
        NEBULA_RING_CAPACITY
    ];

    size_t n =
        telemetry_snapshot(
            &ring,
            events,
            NEBULA_RING_CAPACITY
        );

    telemetry_destroy(
        &ring
    );

    if (
        n != NEBULA_RING_CAPACITY
    ) {
        fprintf(
            stderr,
            "self-test failed: ring size=%zu\n",
            n
        );

        return 1;
    }

    printf(
        "self-test: PASS\n"
    );

    return 0;
}

int main(
    int argc,
    char **argv
) {
    if (
        argc > 1 &&
        strcmp(
            argv[1],
            "--self-test"
        ) == 0
    ) {
        return self_test();
    }

    if (
        nebula_platform_init()
        != 0
    ) {
        return EXIT_FAILURE;
    }

    server_t server;

    if (
        server_start(&server)
        != 0
    ) {
        fprintf(
            stderr,
            "NEBULA failed to start.\n"
        );

        nebula_platform_cleanup();

        return EXIT_FAILURE;
    }

    global_server =
        &server;

#ifdef _WIN32
    SetConsoleCtrlHandler(
        console_handler,
        TRUE
    );
#else
    signal(
        SIGINT,
        signal_handler
    );

    signal(
        SIGTERM,
        signal_handler
    );
#endif

    printf(
        "NEBULA listening on "
        "127.0.0.1:%d\n",
        NEBULA_PORT
    );

    printf(
        "Press Ctrl+C to stop.\n"
    );

    server_run(
        &server
    );

    server_stop(
        &server
    );

    nebula_platform_cleanup();

    printf(
        "NEBULA stopped cleanly.\n"
    );

    return EXIT_SUCCESS;
}
