# Redis in C++

A C++23 implementation of a subset of Redis, with support for strings, lists,
and streams. It includes key expiration, blocking list pops, and stream reads.
You can connect to the server with `redis-cli`.

The server uses POSIX sockets and runs each client connection in a separate
thread. It buffers incomplete requests, processes pipelined commands in order,
and protects shared storage with a mutex.

[Quick start](#quick-start) · [Supported commands](#supported-commands) ·
[Architecture](#architecture) · [Tests](#tests) · [Current scope](#current-scope)

| Area | Implemented behavior |
| --- | --- |
| Strings | Store and retrieve values; set expiration in seconds or milliseconds. |
| Lists | Push, pop, inspect ranges, and wait for an item with `BLPOP`. |
| Streams | Append entries, generate ordered IDs, query ranges, and read across multiple streams. |
| TCP framing | Buffer fragmented requests, process pipelined commands in order, and retain incomplete input. |
| Concurrency | One thread per connection; a mutex protects storage; semaphores wake blocked list readers. |
| Response handling | Encode RESP replies and continue writing when a socket accepts only part of a response. |

## Quick start

### Build and run

Use Linux or WSL with a C++23-capable compiler and a standard library that supports
`std::format` and `std::binary_semaphore`. Run the following from the repository root:

```sh
mkdir -p build
g++ -std=c++23 -O2 -pthread src/*.cpp -o build/redis
./build/redis
```

The server listens on **`0.0.0.0:6379`**. Port 6379 must be available. Stop the
server with `Ctrl+C`; stored data exists only for the lifetime of the process.

<details>
<summary>Build with CMake and vcpkg</summary>

The repository also includes a CMake build that resolves Asio and pthreads through
the [vcpkg manifest](vcpkg.json). It requires CMake 3.13 or newer and a vcpkg
installation. Set `VCPKG_ROOT` to that installation's directory, then run:

```sh
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build
./build/redis
```

The [local launcher](your_program.sh) runs these configure, build, and launch steps
when `VCPKG_ROOT` is set.

</details>

### Try the commands

Install `redis-cli` separately and run these examples in another terminal. It
connects to the server on localhost using its default port, 6379.

```sh
redis-cli PING
redis-cli SET greeting "hello"
redis-cli --raw GET greeting
redis-cli SET session active PX 5000

redis-cli RPUSH jobs job-1 job-2
redis-cli LRANGE jobs 0 -1
redis-cli --raw LPOP jobs

redis-cli XADD events '*' action created
redis-cli XRANGE events - +
redis-cli XREAD STREAMS events 0-0
```

The first three commands return `PONG`, `OK`, and `hello`. The list example appends
two jobs and removes `job-1`. The stream example appends an entry with a generated
ID, then retrieves it by range and by last-seen ID.

To try a blocking read, run this in one terminal:

```sh
redis-cli BLPOP notifications 0
```

Then push an item from another terminal:

```sh
redis-cli RPUSH notifications ready
```

The waiting client receives the key and the removed item. A timeout of `0` waits
indefinitely; a positive timeout is measured in seconds and can be fractional.

## Supported commands

Command names are case-insensitive. The forms below describe the implemented
subset of Redis commands and options.

| Group | Commands and forms | Details |
| --- | --- | --- |
| Connection | `PING`, `ECHO message` | Return `PONG` or echo a bulk string. |
| Strings | `SET key value [EX seconds \| PX milliseconds]`, `GET key` | `GET` returns nil for missing or expired values; expiration is checked during reads. |
| List insertion | `LPUSH key value [value ...]`, `RPUSH key value [value ...]` | Insert at either end and serve waiting readers. |
| List inspection | `LRANGE key start stop`, `LLEN key` | Inclusive ranges support negative indexes. |
| List removal | `LPOP key [count]`, `BLPOP key timeout` | Pop from the head; blocking reads support one key. |
| Type inspection | `TYPE key` | Currently identifies string and stream keys. |
| Stream insertion | `XADD key id field value [field value ...]` | Accept explicit IDs, `*`, or a timestamp with an automatic sequence number such as `1-*`. |
| Stream ranges | `XRANGE key start end` | Inclusive ID ranges; `-` and `+` select the lower and upper bounds. |
| Stream reads | `XREAD STREAMS key [key ...] id [id ...]` | Nonblocking reads of entries strictly after each supplied ID. |

## Architecture

```mermaid
flowchart LR
    Client["TCP client"] -->|bytes| Buffer["Per-connection buffer"]
    Buffer --> Parser["RESP parser"]
    Parser -->|complete command| Commands["Command handlers"]
    Parser -->|incomplete: retain bytes| Buffer
    Commands <--> Storage["Shared in-memory storage"]
    Commands -->|encoded RESP reply| Client
```

Each connection keeps its own input buffer. The parser reports a complete,
incomplete, or invalid command and the number of bytes consumed. The receive loop
executes complete commands in order, retaining unfinished bytes for the next read.
Bulk string lengths determine payload boundaries, so values can contain null bytes
and newlines. Malformed frames receive a protocol error and that connection closes.

Command execution holds one storage mutex across the shared maps and deques.
`BLPOP` registers a waiter while holding the mutex, releases it before waiting on a
binary semaphore, and reacquires it before resolving delivery or cancellation.
Push commands serve waiters in queue order and remove each delivered item from
the list. This lets a client wait while other clients continue issuing commands.

| Source | Responsibility |
| --- | --- |
| [main.cpp](src/main.cpp) | TCP listener, connection threads, input buffering, and complete response writes. |
| [resp_parser.cpp](src/resp_parser.cpp) / [header](src/resp_parser.h) | Parse one RESP array of bulk strings with explicit completion status. |
| [commands.cpp](src/commands.cpp) | Command dispatch, storage, expiration checks, locking, and blocking list reads. |
| [stream_id.cpp](src/stream_id.cpp) | Parse and generate stream IDs, compare ranges, and assemble stream results. |
| [utils.cpp](src/utils.cpp) | Encode RESP strings, integers, errors, nulls, and nested arrays. |

## Tests

The checked-in [concurrency regression test](tests/commands_concurrency.cpp)
exercises the command handlers directly. Build and run it from the repository root:

```sh
mkdir -p build
g++ -std=c++23 -O2 -pthread -Isrc \
  tests/commands_concurrency.cpp src/commands.cpp src/utils.cpp src/stream_id.cpp \
  -o build/commands_concurrency
./build/commands_concurrency
```

It checks:

- Concurrent string reads/writes and list pushes across eight client threads.
- Unique, ordered stream IDs under concurrent appends.
- Immediate and blocked list pops, including wakeups from either push command.
- Exactly-once item delivery when a push overlaps a blocking timeout.
- Removal of timed-out waiters and a 15-second watchdog for deadlocks.

Expected output:

```text
PASS: concurrent storage, blocking delivery, timeout races
```

## Current scope

This is a learning project implementing a subset of Redis behavior. The current
implementation has these boundaries:

- Data is held in memory. Persistence, replication, and transactions are not implemented.
- Input uses RESP arrays of bulk strings; inline commands and RESP3 are not implemented.
- `XREAD` supports explicit IDs and nonblocking reads. `BLOCK`, `COUNT`, and `$` are not implemented.
- Key types use separate storage maps. Consistent type enforcement, list support in `TYPE`, and argument validation across all commands remain incomplete.
- Expired string values are hidden by `GET` but are not reclaimed by a background expiration process.
- One global mutex serializes storage operations; client connections run concurrently, and blocking list waits release that mutex.

The project began with the [CodeCrafters Build Your Own Redis challenge](https://codecrafters.io/challenges/redis).
