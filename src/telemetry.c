#include "nebula.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

uint64_t nebula_now_ms(void) {
#ifdef _WIN32
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);

    ULARGE_INTEGER value;
    value.LowPart = ft.dwLowDateTime;
    value.HighPart = ft.dwHighDateTime;

    return (uint64_t)(value.QuadPart / 10000ULL);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL +
           (uint64_t)ts.tv_nsec / 1000000ULL;
#endif
}

void telemetry_init(telemetry_ring_t *ring) {
    memset(ring, 0, sizeof(*ring));
    pthread_mutex_init(&ring->lock, NULL);
}

void telemetry_destroy(telemetry_ring_t *ring) {
    pthread_mutex_destroy(&ring->lock);
}

void telemetry_push(telemetry_ring_t *ring, event_type_t type,
                    uint32_t worker_id, uint32_t client_id,
                    const char *message) {
    pthread_mutex_lock(&ring->lock);

    size_t index;

    if (ring->count < NEBULA_RING_CAPACITY) {
        index = (ring->head + ring->count) % NEBULA_RING_CAPACITY;
        ring->count++;
    } else {
        index = ring->head;
        ring->head = (ring->head + 1) % NEBULA_RING_CAPACITY;
    }

    telemetry_event_t *e = &ring->items[index];

    e->sequence = ring->next_sequence++;
    e->timestamp_ms = nebula_now_ms();
    e->type = type;
    e->worker_id = worker_id;
    e->client_id = client_id;

    snprintf(
        e->message,
        sizeof(e->message),
        "%s",
        message ? message : ""
    );

    pthread_mutex_unlock(&ring->lock);
}

size_t telemetry_snapshot(telemetry_ring_t *ring,
                          telemetry_event_t *out, size_t cap) {
    pthread_mutex_lock(&ring->lock);

    size_t n = ring->count < cap ? ring->count : cap;

    if (n > 0) {
        size_t start =
            (ring->head + ring->count - n)
            % NEBULA_RING_CAPACITY;

        for (size_t i = 0; i < n; ++i) {
            out[i] =
                ring->items[
                    (start + i) % NEBULA_RING_CAPACITY
                ];
        }
    }

    pthread_mutex_unlock(&ring->lock);
    return n;
}

void metrics_init(metrics_t *m) {
    atomic_init(&m->connections, 0);
    atomic_init(&m->commands, 0);
    atomic_init(&m->work_units, 0);
    atomic_init(&m->errors, 0);
    atomic_init(&m->bytes_in, 0);
    atomic_init(&m->bytes_out, 0);
}

void queue_init(job_queue_t *q) {
    memset(q, 0, sizeof(*q));

    pthread_mutex_init(&q->lock, NULL);
    pthread_cond_init(&q->not_empty, NULL);
    pthread_cond_init(&q->not_full, NULL);
}

void queue_destroy(job_queue_t *q) {
    pthread_mutex_destroy(&q->lock);
    pthread_cond_destroy(&q->not_empty);
    pthread_cond_destroy(&q->not_full);
}

int queue_push(
    job_queue_t *q,
    client_job_t job,
    atomic_bool *running
) {
    pthread_mutex_lock(&q->lock);

    while (
        q->count == NEBULA_MAX_CLIENTS &&
        atomic_load(running)
    ) {
        pthread_cond_wait(
            &q->not_full,
            &q->lock
        );
    }

    if (!atomic_load(running)) {
        pthread_mutex_unlock(&q->lock);
        return -1;
    }

    q->jobs[q->tail] = job;

    q->tail =
        (q->tail + 1)
        % NEBULA_MAX_CLIENTS;

    q->count++;

    pthread_cond_signal(&q->not_empty);

    pthread_mutex_unlock(&q->lock);

    return 0;
}

int queue_pop(
    job_queue_t *q,
    client_job_t *job,
    atomic_bool *running
) {
    pthread_mutex_lock(&q->lock);

    while (
        q->count == 0 &&
        atomic_load(running)
    ) {
        pthread_cond_wait(
            &q->not_empty,
            &q->lock
        );
    }

    if (
        q->count == 0 &&
        !atomic_load(running)
    ) {
        pthread_mutex_unlock(&q->lock);
        return -1;
    }

    *job = q->jobs[q->head];

    q->head =
        (q->head + 1)
        % NEBULA_MAX_CLIENTS;

    q->count--;

    pthread_cond_signal(&q->not_full);

    pthread_mutex_unlock(&q->lock);

    return 0;
}
