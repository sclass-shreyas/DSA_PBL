# OScope — Phase 1

A local, educational operating-system simulator. The desktop and Kernel Inspector visualize **real C++ process state and custom scheduling queues**. This is a fixed-burst simulation, not an emulator or a bootable OS.

## Start on Windows

Double-click **`launch.cmd`**, then use **http://127.0.0.1:8080**. The compiled executable is in `build/oscope.exe`. Keep the server console open; Ctrl+C stops it. All application resources are local; runtime needs no internet, Node.js, Python, or database.

Alternatively, from the project directory:

```powershell
powershell -ExecutionPolicy Bypass -File .\run.ps1
# If port 8080 is occupied:
powershell -ExecutionPolicy Bypass -File .\run.ps1 -Port 8085
```

The server binds only to `127.0.0.1`. Use one browser tab as the simulation controller. No host commands or host file operations are exposed by the simulated terminal.

## Build from source

Use a modern 64-bit C++17 compiler with Windows threading support (MinGW-w64 GCC 12+ or LLVM-MinGW). Legacy MinGW.org GCC 6.3 is insufficient for this server. The headers `cpp-httplib` 0.18.3 and `nlohmann/json` 3.11.3 are vendored under `third_party/`, alongside their MIT licenses, so normal builds do not download dependencies.

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
# Or provide your compiler:
powershell -ExecutionPolicy Bypass -File .\build.ps1 -Compiler C:\path\to\bin\clang++.exe
```

`build.ps1` builds the server and core test executable, runs the tests, and copies frontend assets beside the server. A portable compiler used for this workspace is under `tools/`; it is excluded from source control.

On this machine, Windows application control blocks execution of the separate `simulation_tests.exe` binary. The server and HTTP/browser tests run successfully. `build.ps1 -SkipTests` builds both executables and copies assets without attempting that blocked test execution; it does not disable or modify the Windows policy. The standalone core-test suite is therefore **compiled but not verified as passing** here.

CMake is also supported (3.16+, with a configured C++17 toolchain):

```powershell
cmake -S . -B build-cmake
cmake --build build-cmake --config Release
ctest --test-dir build-cmake -C Release --output-on-failure
```

Run the produced `oscope.exe` from the repository root, or use the frontend copied alongside that executable. The optional command-line arguments are `oscope.exe PORT FRONTEND_DIRECTORY`.

## What is implemented

- Slate desktop, SVG app icons, dock, focused and movable windows, minimize/maximize/close, viewport clamping, simulated clock.
- Calculator (+, −, ×, ÷), session-only text editor, simulated terminal, and a clearly marked file-system placeholder.
- Unique process IDs, preserved PCBs, state transitions, creation and manual termination.
- FCFS and Round Robin (default quantum 2), custom linked and circular queues.
- Play/pause, single step, three playback speeds, reset and the supplied demo workload.
- Inspector with queue internals, CPU state, Gantt timeline, selectable PCB table, manual kill controls, metrics and timestamped engine logs.

Opening Calculator, Text Editor or Terminal creates a workload of 4, 8 or 6 ticks respectively. Every launch has a distinct PID. Finishing that burst does not close the app window or disable its tools. Closing a live application kills its associated process. Inspector and File Explorer create no workload. Reset retains open windows but detaches their old workload identities; they cannot kill a reused PID in the new simulation.

## Architecture

```text
Vanilla HTML/CSS/JS desktop and inspector
              | HTTP / JSON, same origin
cpp-httplib server (src/main.cpp), mutex around each operation
              |
Simulation engine (src/core/simulation.*)
  PCB records / scheduler / clock / bounded event and tick history
              |
LinkedQueue (FCFS) / CircularQueue (RR)
```

The engine is independent of HTTP and frontend code. It exposes `create`, `kill`, `configure`, `tick`, `reset`, `demo` and `state`. JavaScript renders engine responses and requests ticks; it never selects a process, calculates waiting times, or invents engine events. UI state (window position, editor text, calculator input, playback speed) stays in the browser.

One promise chain serializes this page's API requests. One timeout loop issues ticks only after the previous tick finishes. Pause cancels the next timeout and drains an already-issued request; after that response there are no further playback ticks. Creating/killing processes while paused does not advance time. The backend mutex serializes all HTTP access, including reads. Multiple clients see shared state, but should not each run playback: each explicit tick request advances time.

### Tick semantics

At boundary `t`, in this exact order:

1. If CPU is free, dequeue the next ready PID; set RUNNING and first execution time if unset.
2. Increment waiting time for every process still READY.
3. Record the executing PID (or idle) for the interval `[t, t+1)`.
4. Decrement running remaining burst by one and increment its quantum use. Idle also consumes one clock tick.
5. Advance the clock to `t+1`.
6. If remaining is zero, complete the process at `t+1`. Otherwise, for RR, preempt and enqueue it if the quantum expired. Completion takes precedence over quantum expiration.

The next dispatch occurs at the start of the next tick. Thus the CPU display can show “available” at a completion/preemption boundary even with ready work; that boundary adds **no idle execution interval**. Arrivals between ticks are stamped at the current boundary. NEW is transient and logged before READY. Killed processes retain remaining burst, completion time and reason `killed`; naturally finished processes have reason `completed`. PID numbering restarts at 101 on reset; a generation counter distinguishes resets. Reset also restores the circular queue to eight empty slots.

CPU utilization is busy ticks / elapsed ticks. Average waiting includes all retained PCBs. First/completion times use `-1` internally until set (shown as a dash in the table).

### Custom data structures

`src/structures/queues.hpp` contains both manual implementations:

- **LinkedQueue:** owning singly linked nodes, explicit front and rear pointers; O(1) enqueue/dequeue/peek and O(n) removal/traversal. Nodes are released on removal/reset/destruction. Copying is disabled to prevent double deletion. PIDs identify nodes without exposing addresses.
- **CircularQueue:** owned array with explicit front, rear, size and capacity. Rear denotes the **next insertion slot**, so front == rear can mean empty or full; size distinguishes them. Enqueue/dequeue are O(1), except amortized growth; removal is O(n) and shifts subsequent logical entries while retaining order. Capacity doubles safely when full. Empty slots serialize as `-1`. Modulo arithmetic wraps the final slot back to zero. All allocated storage is owned by `unique_ptr`.

Standard containers hold PCB records, serialized snapshots and bounded histories only. They do not substitute for the custom ready queues. Queue insertions are controlled by engine transitions to prevent duplicate ready PIDs. A future scheduler can be added behind the engine without changing the HTTP or desktop layers; additional OS modules are intentionally absent.

## API

All mutation bodies must be JSON objects with `Content-Type: application/json`. Successful responses return a full authoritative snapshot. GET state is read-only.

| Method | Path | Body |
|---|---|---|
| GET | `/api/state` | None |
| POST | `/api/processes` | `{"name":"Worker","burst":5}` (201) |
| POST | `/api/kill` | `{"pid":101}` |
| POST | `/api/tick` | `{}` |
| POST | `/api/config` | `{"algorithm":"RR","quantum":2}` |
| POST | `/api/reset` | `{}` |
| POST | `/api/demo` | `{}` |

Errors return `{"error":"meaningful explanation"}`: 400 invalid input, 404 unknown PID, 409 state conflict, 403 rejected browser origin. Burst: integer 1–1000; quantum: integer 1–100; names: 1–60 UTF-8 bytes, nonblank, no control characters. Algorithm/quantum changes require zero retained PCBs; demo requires an empty simulation at time zero. Reset keeps the scheduler configuration. The demo starts paused through the UI.

Snapshots contain clock/generation/configuration, PCBs, queue order and internal slots/pointers, running PID, quantum usage, history, events and metrics. Limits: 256 retained PCBs, 500 events, 2,000 execution ticks, 1,000,000 total clock ticks and 8 KiB request bodies. Total-time metrics still include ticks that have scrolled out of the history buffer.

## Verification

Core tests run automatically from `build.ps1`. Additional test tools are optional development dependencies, not application dependencies:

```powershell
.\build\simulation_tests.exe
python tests/api_tests.py
python -m pip install playwright
python -m playwright install chromium
python tests/browser_tests.py
```

The Python suites launch their own C++ server on ports 18081/18082, then stop it. Browser screenshots are saved in `tests/artifacts/`. See `TEST_RESULTS.md` for the checks actually executed in this workspace.

## Three-minute progress-review walkthrough

1. Open OScope. Explain that C++ owns every process and scheduling decision. The inspector itself consumes no simulated CPU.
2. Keep **FCFS**, click **Load demo workload**. Point to linked nodes P101/P102/P103 and front/rear pointers. Open Process table to show arrival 0 and bursts 5/3/4.
3. Click **Step +1**. P101 is dequeued and RUNNING. Inspect the genuine NEW → READY, enqueue, dequeue and dispatch events. Play to completion, then pause: P101 `[0,5)`, P102 `[5,8)`, P103 `[8,12)`.
4. **Reset**, select **Round Robin**, leave quantum **2**, and load demo. Explain actual circular slots and rear as next insertion position. Step twice to show quantum expiration and P101 moving to the rear. Play to completion: P101 `[0,2)`, P102 `[2,4)`, P103 `[4,6)`, P101 `[6,8)`, P102 `[8,9)`, P103 `[9,11)`, P101 `[11,12)`.
5. Pause, open Calculator, calculate `7 + 5`, then inspect its new PCB. Its four-tick CPU burst is separate from calculator interactions. Open Terminal and try `help`, `create Worker 3`, `ps`, `status`, and `kill PID`.
6. End by identifying the DSA contribution: pointer-based FIFO versus array-based circular FIFO, actual backend state visualization, and deterministic scheduler tests.

## Phase 1 limitations

Single CPU, integer fixed bursts, no blocking/I/O, no background app workloads, and no persistence across server restarts. Window/editor state is browser-local. File Explorer is informational. Paging, memory allocation, synchronization, deadlocks, real file systems, SJF and priority scheduling are intentionally not implemented. Histories are bounded; reset clears retained PCBs and history. Desktop is primarily designed for laptop screens; smaller windows may scroll. This is a local teaching prototype, not a network service or real OS.
