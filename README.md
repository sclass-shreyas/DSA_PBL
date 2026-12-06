# OScope

## Interactive Operating System Simulator

OScope is a C11 educational simulator that lets students watch operating-system algorithms execute through real data structures. It combines a simulated desktop with a live Kernel Inspector, process control blocks, CPU schedulers, synchronization labs, and a virtual file system.

> OScope is a local teaching tool. It is not a bootable operating system, emulator, virtual machine, or Windows file manager.

## Quick start

Requirements: Windows, PowerShell, and a C11 compiler. The repository includes an LLVM-MinGW compiler under `tools/` when available.

From the repository folder:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
powershell -ExecutionPolicy Bypass -File .\run.ps1
```

Open [http://127.0.0.1:8080](http://127.0.0.1:8080). To use another port:

```powershell
powershell -ExecutionPolicy Bypass -File .\run.ps1 -Port 8085
```

You can also double-click `launch.cmd`. The server binds to loopback only. Keep the console open while using OScope; press `Ctrl+C` to stop it.

If Windows blocks the standalone test executable, build the application without running that executable:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -SkipTests
```

## What to show in a presentation

1. Open **Kernel Inspector** and explain that it is a viewer; opening it does not create a process.
2. Select **FCFS**, choose **Load demo workload**, and show the linked-list queue containing P101, P102 and P103.
3. Use **Step +1** to show dispatch, CPU execution, PCB updates, queue operations and timestamped events.
4. Let FCFS finish. The expected execution order is `P101: 0–5`, `P102: 5–8`, `P103: 8–12`.
5. Reset, select **Round Robin**, keep the quantum at `2`, and load the demo again. Show the circular array slots and wraparound.
6. Run the demo. The expected order is `P101: 0–2`, `P102: 2–4`, `P103: 4–6`, `P101: 6–8`, `P102: 8–9`, `P103: 9–11`, `P101: 11–12`.
7. Open **Concurrency Lab** to demonstrate Readers–Writers policies and Dining Philosophers deadlock prevention.
8. Open **File Explorer** to demonstrate the session-only virtual file system.

## Implemented features

### Process management and scheduling

- C11 process manager with process control blocks and states: `NEW`, `READY`, `RUNNING`, and `TERMINATED`.
- FCFS using a manually implemented linked queue.
- Round Robin using a manually implemented circular queue.
- LIFO using a manually implemented stack.
- Priority scheduling using a manually implemented binary min-heap.
- Play, pause, single-step, reset, speed control, configurable quantum, demo workload, Gantt timeline, metrics, PCB inspection, event history, and manual termination.
- The frontend renders backend state; scheduling decisions and algorithm logs come from C.

### Concurrency Lab

- Readers–Writers with reader-preference and writer-preference policies.
- FIFO waiting queues, shared-reader access, exclusive-writer access, mutex and resource-lock events.
- Dining Philosophers with five participants and forks.
- A naive strategy that can reach a controlled deadlock.
- A lower-fork-first resource-order strategy that prevents circular wait.
- Deterministic clocks, wait-for graph data, fork ownership, participant state, and source-line event highlighting.

### Virtual desktop applications

- Kernel Inspector: the main teaching interface.
- Calculator: functional arithmetic; opening it creates a four-tick simulated workload.
- Text Editor: session-only editing; opening it creates an eight-tick workload.
- Terminal: supports `help`, `ps`, `status`, `clear`, `kill PID`, and `create NAME BURST`.
- File Explorer: session-only virtual folders and text files with create, open, edit, save, rename, delete, navigation, and search.
- Simulated system clock, movable windows, focus/layering, minimize, maximize, close, taskbar, and viewport clamping.

## Architecture

```text
HTML / CSS / JavaScript desktop
            │ JSON over HTTP
            ▼
       C11 HTTP server
            │
            ▼
  C simulation and lab engines
            │
            ├── process manager and schedulers
            ├── linked queue / circular queue / stack / min-heap
            ├── Readers–Writers / Dining Philosophers
            └── virtual file system
```

The active backend is C11:

- `src/main.c` — loopback HTTP server and API routing
- `src/core/simulation.c` — process state, scheduling, clock, events, history
- `src/core/concurrency.c` — Readers–Writers and Dining Philosophers
- `src/core/filesystem.c` — session-only virtual file system
- `src/structures/structures.c` — linked queue, circular queue, stack, and min-heap

The browser is a presentation layer. It does not implement scheduling, fabricate synchronization state, access host files, or execute host shell commands. The HTTP server is intentionally single-threaded and deterministic for teaching and reproducibility.

## API overview

All mutations use JSON `POST` requests and return C-owned state.

| Method | Endpoint | Purpose |
|---|---|---|
| `GET` | `/api/state` | Read process and scheduler state |
| `POST` | `/api/processes` | Create a process |
| `POST` | `/api/kill` | Terminate a process |
| `POST` | `/api/config` | Select `FCFS`, `RR`, `LIFO`, or `PRIORITY` |
| `POST` | `/api/tick`, `/api/reset`, `/api/demo` | Control the simulation |
| `POST` | `/api/fs/*` | Browse and modify the virtual file system |
| `POST` | `/api/concurrency/rw/*` | Control Readers–Writers |
| `POST` | `/api/concurrency/dp/*` | Control Dining Philosophers |

## Build details

The PowerShell build compiles only C11 sources with warnings treated as errors. It writes executables and copied frontend assets to the repository’s local `build/` directory. If an OScope server is already running, it selects an alternate executable name so the active session is not interrupted.

```powershell
# Build and run C unit tests
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1

# Build without launching the standalone test executable
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -SkipTests

# Optional CMake build
cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake --config Release
ctest --test-dir build-cmake -C Release --output-on-failure
```

## Verification

The repository includes three validation layers:

- `tests/simulation_tests.c` checks the C data structures, schedulers, process transitions, file system, and concurrency invariants.
- `tests/api_tests.py` exercises the compiled server over HTTP, including input validation and exact scheduling timelines.
- `tests/browser_tests.py` checks desktop interactions and visual state with Playwright when Chromium is installed.

```powershell
python tests\api_tests.py
python tests\browser_tests.py
```

See [TEST_RESULTS.md](TEST_RESULTS.md) for the latest recorded verification results.

## Current limitations

- One simulated CPU and deterministic integer bursts.
- No paging, virtual memory, blocking I/O, priority aging, or multicore execution.
- The virtual file system is cleared when the server exits.
- Synchronization labs model algorithmic behavior; they do not create real OS threads.
- The HTTP service is intentionally local and single-threaded.
- The small request parser supports the flat JSON objects used by this application rather than every form of JSON.

## Project status

OScope is a Phase 1/college demonstration project. Its strongest teaching points are the C implementations of queues, stack, heap, process control, scheduling, synchronization state, and the live connection between backend data structures and the desktop visualization.
