# NEBULA — C17 Cross-Platform Terminal Observatory

NEBULA is a systems-programming portfolio project built in C17.

It is intentionally different from a conventional task scheduler:
it is a concurrent TCP server with a worker pool, custom protocol,
telemetry ring buffer, atomics, synchronization primitives and
graceful shutdown.

## Architecture

```text
                     TCP CLIENTS
                          |
                          v
                   +--------------+
                   | accept()     |
                   +------+-------+
                          |
                          v
                 +-----------------+
                 | bounded queue   |
                 +--------+--------+
                          |
              +-----------+-----------+
              |           |           |
              v           v           v
           worker 0    worker 1    worker 2 ... worker N
              |           |           |
              +-----------+-----------+
                          |
                          v
                   command engine
                          |
             +------------+------------+
             |                         |
             v                         v
        atomic metrics          telemetry ring
             |                         |
             +------------+------------+
                          |
                          v
                   observability
```

## Supported environments

- Windows + MSYS2/MinGW
- Linux
- macOS (POSIX path)

The socket layer is abstracted through `socket_t` and platform
initialization helpers.

## Windows / MSYS2

Open the **MSYS2 MinGW 64-bit** terminal and run:

```bash
make clean
make
make client
make test
```

Then:

```bash
./nebula
```

In another terminal:

```bash
./nebula_client
```

## Linux / macOS

```bash
make
make client
make test
./nebula
```

## Protocol

```text
PING
STATUS
SPAWN
SPAWN <n>
STREAM
QUIT
```

Example:

```text
PING
PONG

STATUS
connections=1 commands=2 work=0 errors=0 workers=4

SPAWN 100
spawned=100
```

## Concepts demonstrated

- C17
- pthreads
- mutexes
- condition variables
- C11 atomics
- TCP sockets
- Winsock / POSIX portability
- bounded producer/consumer queue
- ring buffer
- graceful shutdown
- signal / console control handling
- manual memory management
- partial-send handling
- protocol parsing
- concurrent clients
- telemetry
- low-level observability

No external C libraries are required.
