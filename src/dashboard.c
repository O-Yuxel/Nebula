#include "nebula.h"

#include <stdio.h>

static unsigned long long load64(
    const atomic_uint_fast64_t *value
) {
    return (unsigned long long)
        atomic_load(value);
}

void dashboard_render(
    const server_t *s
) {
    printf("\033[2J\033[H");

    printf(
        "========================================================\n"
    );

    printf(
        "                 NEBULA OBSERVATORY\n"
    );

    printf(
        "========================================================\n"
    );

    printf(
        " state        : %-35s\n",
        atomic_load(&s->running)
            ? "ONLINE"
            : "STOPPED"
    );

    printf(
        " workers      : %-35zu\n",
        s->worker_count
    );

    printf(
        " connections  : %-35llu\n",
        load64(&s->metrics.connections)
    );

    printf(
        " commands     : %-35llu\n",
        load64(&s->metrics.commands)
    );

    printf(
        " work units   : %-35llu\n",
        load64(&s->metrics.work_units)
    );

    printf(
        " errors       : %-35llu\n",
        load64(&s->metrics.errors)
    );

    printf(
        " bytes in     : %-35llu\n",
        load64(&s->metrics.bytes_in)
    );

    printf(
        " bytes out    : %-35llu\n",
        load64(&s->metrics.bytes_out)
    );

    printf(
        "========================================================\n"
    );
}
