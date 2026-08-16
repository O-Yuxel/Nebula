#ifndef NEBULA_H
#define NEBULA_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <pthread.h>
#include <stdatomic.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_t;
#define NEBULA_INVALID_SOCKET INVALID_SOCKET
#define nebula_close_socket closesocket
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
typedef int socket_t;
#define NEBULA_INVALID_SOCKET (-1)
#define nebula_close_socket close
#endif

#define NEBULA_PORT 7777
#define NEBULA_BACKLOG 32
#define NEBULA_WORKERS 4
#define NEBULA_RING_CAPACITY 256
#define NEBULA_MAX_LINE 512
#define NEBULA_MAX_CLIENTS 64

typedef enum {
    EVENT_CONNECT,
    EVENT_DISCONNECT,
    EVENT_COMMAND,
    EVENT_WORK,
    EVENT_ERROR
} event_type_t;

typedef struct {
    uint64_t sequence;
    uint64_t timestamp_ms;
    event_type_t type;
    uint32_t worker_id;
    uint32_t client_id;
    char message[96];
} telemetry_event_t;

typedef struct {
    telemetry_event_t items[NEBULA_RING_CAPACITY];
    size_t head;
    size_t count;
    uint64_t next_sequence;
    pthread_mutex_t lock;
} telemetry_ring_t;

typedef struct {
    atomic_uint_fast64_t connections;
    atomic_uint_fast64_t commands;
    atomic_uint_fast64_t work_units;
    atomic_uint_fast64_t errors;
    atomic_uint_fast64_t bytes_in;
    atomic_uint_fast64_t bytes_out;
} metrics_t;

typedef struct {
    socket_t fd;
    uint32_t id;
} client_job_t;

typedef struct {
    client_job_t jobs[NEBULA_MAX_CLIENTS];
    size_t head;
    size_t tail;
    size_t count;
    pthread_mutex_t lock;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
} job_queue_t;

typedef struct server server_t;

typedef struct {
    server_t *server;
    uint32_t id;
} worker_context_t;

struct server {
    socket_t listen_fd;
    pthread_t workers[NEBULA_WORKERS];
    size_t worker_count;
    job_queue_t queue;
    telemetry_ring_t telemetry;
    metrics_t metrics;
    atomic_bool running;
    atomic_uint next_client_id;
};

uint64_t nebula_now_ms(void);

int nebula_platform_init(void);
void nebula_platform_cleanup(void);

void telemetry_init(telemetry_ring_t *ring);
void telemetry_destroy(telemetry_ring_t *ring);
void telemetry_push(telemetry_ring_t *ring, event_type_t type,
                    uint32_t worker_id, uint32_t client_id,
                    const char *message);
size_t telemetry_snapshot(telemetry_ring_t *ring,
                          telemetry_event_t *out, size_t cap);

void metrics_init(metrics_t *m);
void queue_init(job_queue_t *q);
void queue_destroy(job_queue_t *q);
int queue_push(job_queue_t *q, client_job_t job, atomic_bool *running);
int queue_pop(job_queue_t *q, client_job_t *job, atomic_bool *running);

int server_start(server_t *server);
void server_stop(server_t *server);
void server_run(server_t *server);

void dashboard_render(const server_t *server);

#endif
