# OScope

## Interactive Operating System Simulator

OScope is a C11 educational simulator that connects a desktop interface to a live process scheduler and virtual file system. Desktop applications create simulator processes, and the Kernel Inspector shows their state as the scheduler runs.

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
4. Let FCFS finish. The expected execution order is `P101 [0, 5)`, `P102 [5, 8)`, `P103 [8, 12)`.
5. Reset, select **Round Robin**, keep the quantum at `2`, and load the demo again. Show the circular array slots and wraparound.
6. Run the demo. The expected order is `P101 [0, 2)`, `P102 [2, 4)`, `P103 [4, 6)`, `P101 [6, 8)`, `P102 [8, 9)`, `P103 [9, 11)`, `P101 [11, 12)`.
7. Open **File Explorer**, choose **New text file**, name it, and open it in **Text Editor**. You can also add folders, create files inside them, and save your own text.
8. In Text Editor, choose **Open in read mode** or **Open in write mode**. Readers can share a file; a writer gets exclusive access. A writer or reader that conflicts with an existing lock waits until that lock is released.
9. Open multiple Editors on the same file and use **OScope Guide** to inspect their real PIDs, lock state, kernel events, and live resource-allocation graph. Granted access draws a file-to-process edge; a blocked request draws a process-to-file edge.
10. Open Editors on different files to see independent lock domains. Switch between reader-preference and writer-preference in the Guide to compare which waiting request is granted next. The graph shows file contention; this single-resource case is not a deadlock detector.

## Implemented features

### Process management and scheduling

- C11 process manager with process control blocks and states: `NEW`, `READY`, `RUNNING`, and `TERMINATED`.
- FCFS using a manually implemented linked queue.
- Round Robin using a manually implemented circular queue.
- LIFO using a manually implemented stack.
- Priority scheduling using a manually implemented binary min-heap.
- Play, pause, single-step, reset, speed control, configurable quantum, demo workload, Gantt timeline, metrics, PCB inspection, event history, and manual termination.
- The frontend renders backend state; scheduling decisions and algorithm logs come from C.

### Interactive OScope Guide

- A state-aware file-lock walkthrough with multiple Editor processes, policy selection, reset, live per-file lock state, and recent kernel events.
- A live resource-allocation graph maps every open file and real Editor PID: file-to-process arrows indicate granted locks; process-to-file arrows indicate waiting requests.
- Text Editor starts with an untitled document; choose **Open or create a file** to use File Explorer. Opening a selected virtual file offers read or write mode and uses the Editor's actual simulator PID.
- Multiple readers may share a file; a writer receives exclusive edit/save access. Locks on separate files do not block one another.
- Closing an Editor releases its lock or cancels its waiting request.

### Virtual desktop applications

- Kernel Inspector: the main teaching interface.
- Calculator: functional arithmetic; opening it creates a four-tick simulated workload.
- Text Editor: starts untitled, opens files through File Explorer, offers read/write modes, and saves under file-lock control.
- Terminal: supports `help`, `ps`, `status`, `clear`, `kill PID`, and `create NAME BURST`.
- File Explorer: virtual folders and text files with create, open, edit, save, rename, delete, navigation, and search. Files remain after closing an Editor and are cleared when the OScope server stops.
- Simulated system clock, movable windows, focus/layering, minimize, maximize, close, taskbar, and viewport clamping.

## Architecture

```text
HTML / CSS / JavaScript desktop
            | JSON over HTTP
            v
       C11 HTTP server
            |
            v
  C simulation and lab engines
            |
            +-- process manager and schedulers
            +-- linked queue / circular queue / stack / min-heap
            +-- PID-linked Readers-Writers guide
            +-- virtual file system
```

The active backend is C11:

- `src/main.c` - loopback HTTP server and API routing
- `src/core/simulation.c` - process state, scheduling, clock, events, history
- `src/core/concurrency.c` - Readers-Writers and Dining Philosophers
- `src/core/filesystem.c` - session-only virtual file system
- `src/structures/structures.c` - linked queue, circular queue, stack, and min-heap
- `src/core/request_json.c` - strict parser for bounded flat JSON request objects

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
| `POST` | `/api/guide/reset` | Reset the shared document walkthrough |
| `POST` | `/api/concurrency/rw/request`, `/release`, `/state` | Request, release, and inspect PID-linked locks |

## Build details

The PowerShell build compiles only C11 sources with warnings treated as errors. It writes executables and copied frontend assets to the repository's local `build/` directory. If an OScope server is already running, it selects an alternate executable name so the active session is not interrupted.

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

- `tests/simulation_tests.c` checks C data structures, scheduling, process transitions, and concurrency invariants.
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
