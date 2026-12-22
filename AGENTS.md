# AGENTS.md

This file provides guidance to AI coding assistants (Posit Assistant, Claude Code, etc.) when working with code in this repository. Posit Assistant loads it automatically as project context for every conversation in this workspace.

## Overview

**nanonext** is an R package providing a binding to NNG (Nanomsg Next Gen), a high-performance messaging library. The package is implemented almost entirely in C, wrapping the NNG C library to provide R interfaces for socket-based messaging, asynchronous I/O operations, HTTP/WebSocket servers, and distributed computing primitives.

## Common Development Commands

```bash
# Install package from source
R CMD INSTALL .

# Build tarball then run full CRAN checks (tests + docs + examples)
R CMD build . && R CMD check nanonext_*.tar.gz

# Install then run tests against the installed package
R CMD INSTALL . && Rscript -e 'testthat::test_local(load_package = "installed")'

# Build roxygen2 documentation
Rscript -e 'devtools::document()'

# Precompile vignettes (must be done before R CMD build when vignettes change)
Rscript dev/vignettes/precompile.R
```

### Interactive Sessions (Positron)

- Tests exercise the **installed** package. After editing C or R sources, reinstall (`R CMD INSTALL .`) and restart the R session before re-testing; the previously loaded DLL otherwise masks changes.
- Run tests with `Rscript -e 'testthat::test_local(load_package = "installed")'`. This defaults to the full suite when `NOT_CRAN` is unset, including child processes, fixed ports and local servers; use `NOT_CRAN=false` for the CRAN subset.
- Do not use `devtools::test()` as the runner: it uses `load_all()`, while child `Rscript` processes in the stream and launch-server tests load the installed copy, so the two can differ.
- `R CMD INSTALL .` / `Rscript` / `./configure` are pre-approved shell commands (see `.claude/settings.local.json`); prefer them over ad-hoc alternatives.

### Compilation

The `configure` script detects a system `libmbedtls` (3.6.x, with the SSL cookie module) and `libnng` (>= 2.1.0, with working TLS and non-blocking sends, which upstream 2.1.0 lacks); if not found, the bundled sources are compiled **directly into `nanonext.so`** via explicit per-object rules in `src/Makevars` (no cmake, no static archives, no install step). To force compilation of the bundled libraries: `Sys.setenv(NANONEXT_LIBS = 1)`.

`configure` ports NNG's POSIX feature probes to portable shell (setting the `NNG_HAVE_*` macros and selecting the poller / random-source variant), then substitutes the include flags, defines, link flags and bundled object lists into `src/Makevars.in`. Windows uses fully static `src/Makevars.win` / `src/Makevars.ucrt` (no configure step). All three Makevars are **generated artifacts** ("do not edit by hand") produced by `tools/generate_makevars.sh` from the `tools/*.list` source lists — the single source of truth. See `## Build System` below.

### Testing

Tests use testthat edition 3 and live under `tests/testthat/`. Error checks are snapshots in `tests/testthat/_snaps/`; messages are not compared on CRAN. Some tests only run when `NOT_CRAN=true` or on specific platforms.

## Core Architecture

### Dual Interface Design

1. **Functional Interface**: Socket objects passed as first argument to functions like `send()`, `recv()`, `dial()`, `listen()`
2. **Object-Oriented Interface**: Nano objects with methods accessible via `$send()`, `$recv()`, etc.

### C Source Organization

Each `.c` file defines a compilation unit guard macro (e.g., `NANONEXT_PROTOCOLS`, `NANONEXT_HTTP`, `NANONEXT_TLS`) before `#include "nanonext.h"`, which conditionally includes the relevant NNG headers for that compilation unit.

Key files:
- `src/nanonext.h` - Main header: type definitions, macros, all C function declarations
- `src/core.c` - Serialization/unserialization, refhook system
- `src/proto.c` - Protocol implementations (socket opening, option handling)
- `src/aio.c` - Async I/O operations, callbacks, `race_aio()`
- `src/comms.c` - Send/receive operations and data marshaling
- `src/sync.c` - Synchronization primitives (condition variables, mutexes)
- `src/thread.c` - Thread management, interruptible waits
- `src/ncurl.c` - HTTP client (`ncurl`, `ncurl_aio`, `ncurl_session`)
- `src/server.c` - HTTP/WebSocket server, streaming handlers
- `src/dispatcher.c` - C-level task dispatcher (used by mirai package)
- `src/tls.c` - TLS configuration and certificate generation
- `src/init.c` - Package initialization, `.Call` registration, symbol definitions

### R Source Organization

- `R/socket.R` - Socket creation (functional interface)
- `R/nano.R` - Nano object creation (OO interface)
- `R/sendrecv.R` - Send/receive operations
- `R/listdial.R` - Listener/Dialer management (`dial()`, `listen()`)
- `R/context.R` - Context and RPC operations (`context()`, `request()`, `reply()`)
- `R/opts.R` - Option getting/setting (`opt()`, `opt<-()`)
- `R/aio.R` - Async I/O wrappers (`send_aio`, `recv_aio`, `race_aio`, `collect_aio`)
- `R/server.R` - HTTP/WebSocket server (`http_server`, `handler`, `handler_ws`, `handler_stream`, `format_sse`)
- `R/dispatcher.R` - C-level dispatcher entry point (internal, for mirai)
- `R/ncurl.R` - HTTP client functions
- `R/stream.R` - Low-level WebSocket/stream interfaces
- `R/tls.R` - TLS configuration and certificate generation
- `R/sync.R` - Synchronization primitives (`cv`, `wait`, `pipe_notify`)

### External Dependencies

Bundled in source:
- `libnng` (messaging library) - in `src/nng/`, pinned to upstream `main` commit `a19fd178` (v2.1.0-19, `2.2.0-dev`)
- `libmbedtls` v3.6.5 (TLS implementation) - in `src/mbedtls/`, cut from the trimmed `365lite` branch of the `shikokuchuo/mbedtls` fork

### Thread-to-R Callback Pattern

NNG callbacks run on background threads and cannot call R directly. The package uses the `later` package (`Suggests`, lazily loaded) to schedule R callbacks on the main thread. The `eln2` function pointer (set by `nano_load_later()`) is the bridge. This pattern is used by: promise resolution (`promises` package integration via `as.promise` methods for `recvAio`/`ncurlAio`), WebSocket `on_message`/`on_open`/`on_close` callbacks, HTTP streaming `on_request`/`on_close` callbacks.

## Key Implementation Details

### Object System

S3 classes backed by external pointers tagged with symbols (defined in `src/init.c`, e.g. `nano_SocketSymbol`, `nano_CvSymbol`, `nano_HttpServerSymbol`). External pointers are stored in pairlists (CAR = pointer, CDR = protected data, TAG = type symbol). Finalizers handle C resource cleanup. The `nano_precious` environment prevents premature GC of R objects referenced by C code.

### Memory Management

- `NANO_ALLOC` / `NANO_FREE` macros for buffer management
- `nano_PreserveObject` / `nano_ReleaseObject` for protecting R objects from GC in the `nano_precious` environment
- Pointer validity checked via `NANO_PTR_CHECK(x, tag)` (verifies tag matches and pointer is non-NULL)

### Error Handling

- NNG errors are integer codes; `mk_error(xc)` creates objects of class `"errorValue"`
- `ERROR_OUT(xc)` macro calls `Rf_error()`, `ERROR_RET(xc)` returns an error value
- Functions generally return error values rather than throwing R errors

### HTTP/WebSocket Server Architecture

`src/server.c` implements a multi-handler HTTP server with WebSocket and chunked streaming support. Handler types (discriminated by integer `type` field): 1=HTTP callback, 2=WebSocket, 3=static file, 4=directory, 5=inline content, 6=redirect, 7=HTTP streaming. WebSocket and streaming connections use a state machine (`CONN_STATE_OPEN` → `CONN_STATE_CLOSING` → `CONN_STATE_CLOSED`) with mutex protection to prevent races between NNG threads and R's main thread.

### Vignettes

Vignettes are precompiled because they require live network connections. Edit source files in `dev/vignettes/_*.Rmd` (not the compiled output in `vignettes/*.Rmd`), then run `Rscript dev/vignettes/precompile.R` to regenerate.

## Build System

The bundled NNG and Mbed TLS sources compile directly into `nanonext.so`/`.dll` (no cmake, no static archives, no install step). cmake is **not** a build dependency; it is used only by the vendoring tooling as a verification oracle.

- `configure` - POSIX shell script for Unix-like systems. Detects system libs; if absent, ports NNG's POSIX feature probes (`nng_check_func`/`sym`/`lib`/`struct_member`) to set the `NNG_HAVE_*` macros, selects the poller (`kqueue`/`epoll`+`eventfd`/`poll`/`select`, with its `NNG_POLLQ_*` define) and random source (`arc4random`/`getentropy`/`getrandom`/`urandom`), and substitutes flags + object lists into `src/Makevars.in`. No `configure.win`/`configure.ucrt` (Windows Makevars are static).
- Unsupported-platform fallback: when the bundled NNG is needed but the target lacks NNG's POSIX threading/socket headers (a genuinely non-POSIX OS), `configure` builds a **stub** instead of failing. The probe is compile-only (header presence) by design — WebAssembly/Emscripten provides these headers and builds fine (`-pthread` only enables runtime threading), so a wasm build must not stub. `generate_stub` emits `src/stub.c` (a generated artifact) registering every routine from `src/init.c`'s `callMethods[]` bound to a single `Rf_error` stub, plus a trivial `OBJECTS = stub.o` Makevars; the package installs and loads but its functions error when called, keeping dependents installable. The probe only fires when a trivial compile succeeds (a broken compiler fails the real build loudly, not silently stubbed). Every platform CRAN checks has the POSIX layer, so the stub never displaces the real build there.
- `src/Makevars.in` (POSIX template), `src/Makevars.win` / `src/Makevars.ucrt` (static, byte-identical, 64-bit UCRT only: R >= 4.2 / Rtools42+) - **generated artifacts**, "do not edit by hand".
- `tools/` - the single source of truth and maintenance contract:
  - `tools/*.list` - authoritative object lists (the only hand-/auto-maintained build inputs).
  - `tools/generate_makevars.sh` - emits the three Makevars from the `.list` files.
  - `tools/update_nng.sh` / `tools/update_mbedtls.sh` - re-vendor a pinned ref, strip cmake, apply patches, regenerate lists + Makevars. `--verify` diffs the lists against a fresh cmake oracle (drift guard). The NNG oracle needs a Mbed TLS 3.6.x SDK built with `MBEDTLS_SSL_COOKIE_C` (`MBEDTLS_ROOT_DIR`); pass `NNG_WIN_ORACLE_DIR` (a Windows/mingw-w64 UCRT cmake build) to also verify the Windows list and defines. The Mbed TLS updater sources the fork branch above, removes its explicit `PRUNE` set, and keeps the committed `mbedtls_config.h`.
  - `tools/patch_nng.sh` / `tools/patch_mbedtls.sh` - idempotent patches neutering the compiled-code diagnostics (NNG debug `abort`/`vprintf` → `__builtin_trap`/no-ops; Mbed TLS `printf`/`fprintf`/`exit` → no-op `*_MACRO`s) so `tools:::check_compiled_code()` is clean. Every `patch_nng.sh` rule has a post-condition, and a rule that no longer matches upstream is fatal. It also carries upstream fixes (an abort arriving after an aio has produced a message or connection no longer overwrites its result, and one arriving between the stages of an HTTP transaction is not lost; cancelling the head TLS send also aborts the transport receive, so timeouts apply during a stalled handshake; zero-timeout operations on message queues, bus sockets and respondent replies are attempted before failing (from the unmerged nanomsg/nng#2454); each Windows resolver thread has its own slot, from the unmerged nanomsg/nng#2447), a Windows wall-clock fallback for Rtools42, which has no `timespec_get()`, the Windows `<afunix.h>` capability patch, and the transitional Windows `ipc://` named-pipe shim (its own section, to be deleted once mirai uses `winpipe://`).
- Symbol visibility: `PKG_CFLAGS = $(C_VISIBILITY)` (`-fvisibility=hidden`) reaches every object via `$(ALL_CFLAGS)`, hiding the bundled `nng_*`/`mbedtls_*` symbols (verify with `nm`).
- Environment variables: `INCLUDE_DIR`, `LIB_DIR`, `NANONEXT_LIBS` (force-bundled build).

## Reference Material

`.claude/` contains design plans, performance analyses, and audit notes from past work (e.g. HTTP/WebSocket server design and benchmarking, wasm compilation, NNG bundled-vs-upstream divergence audit, R 4.6 non-API migration). These are not loaded automatically — consult them when working on the related subsystem.

## Code Style

- C functions registered for `.Call` use `rnng_` prefix
- Internal C functions and types use `nano_` prefix
- R code uses snake_case; internal functions use `.function` prefix (e.g., `.context`)
- C macros for common operations: `NANO_PTR`, `NANO_DATAPTR`, `NANO_STRING`, `NANO_VECTOR`
