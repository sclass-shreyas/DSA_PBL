# OScope — Operating System Simulator

OScope is a local teaching simulator for process management, CPU scheduling, synchronization and a simulated virtual filesystem. The active backend is C11; the desktop is HTML, CSS and JavaScript. It is not a real operating system and File Explorer never accesses the Windows filesystem.

## Run on Windows

From the project directory:

```powershell
powershell -ExecutionPolicy Bypass -File .\run.ps1
# Optional port override:
powershell -ExecutionPolicy Bypass -File .\run.ps1 -Port 8085
```

Open http://127.0.0.1:8080. The server binds to loopback. `launch.cmd` builds if needed and starts OScope. Keep its console open; Ctrl+C stops the server.

## Build

The build uses bundled LLVM-MinGW Clang when available, or `clang` from PATH. It compiles only `.c` files as C11. Executables and frontend assets go to `E:\OScope\build`; temporary files and all created cache, log, test-result and simulated-data directories are under `E:\OScope`.

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
# CMake alternative; keep its metadata and objects on E:
cmake -S . -B E:/OScope/build/cmake -DCMAKE_BUILD_TYPE=Release
cmake --build E:/OScope/build/cmake --config Release
ctest --test-dir E:/OScope/build/cmake -C Release --output-on-failure
```

## Implemented features

- FCFS with a custom linked queue; Round Robin with a custom circular queue.
- Educational non-preemptive LIFO with a custom C stack. The actual backend stack is shown top-first; older work can starve.
- Non-preemptive Priority scheduling with a custom C binary min-heap. Lower numbers have higher priority; ties use arrival time, then PID. The inspector draws parent-to-child arrows from real heap indexes, highlights heapify swaps returned by C, shows the array and explains the legend.
- Play/pause, manual step, speed controls, reset, demo workload, Gantt timeline, PCB table, events, metrics and process termination.
- Simulated File Explorer: nested folders and text files, create/open/edit/save, rename/delete, back/forward/parent navigation, recursive search, hierarchy, metadata and 1 MiB capacity. It is session-only and clears when the server exits.
- **Concurrency Lab** with deterministic Readers–Writers reader-preference and writer-preference policies, shared read locks, exclusive write locks, waiting queues, events and counters.
- Dining Philosophers with five participants and forks, a naive strategy that reaches a controlled deadlock, and a resource-order strategy that prevents cycles. The wait-for graph, fork owners, participant states, completed meals and deadlock state come from C.
- Both concurrency demonstrations use a deterministic clock and show the relevant C solution excerpt. C sends the active line number with each simulation state; the frontend highlights it. No real threads or random timing are used.
- Calculator, session-only editor and simulated terminal. Opening those three apps creates the existing 4, 8 and 6 tick workloads. Kernel Inspector and File Explorer are utility windows and intentionally create no CPU process.

The C backend is in `src/main.c`, `src/core/` and `src/structures/`. The HTTP server handles requests sequentially on a loopback socket. The frontend renders returned state; it does not invent stacks, heaps, locks, fork ownership or participant states. Legacy C++ sources and vendored headers remain for reference but are excluded from active PowerShell and CMake builds.

## API

All mutations use JSON POST requests. Simulation mutations return a full process snapshot; filesystem and concurrency operations return their corresponding C-owned state.

| Method | Path | Purpose |
|---|---|---|
| GET | `/api/state` | Read scheduler state |
| POST | `/api/processes`, `/api/kill` | Create or terminate a process |
| POST | `/api/config` | Select `FCFS`, `RR`, `LIFO`, or `PRIORITY` |
| POST | `/api/tick`, `/api/reset`, `/api/demo` | Control CPU simulation |
| POST | `/api/fs/list`, `/api/fs/create`, `/api/fs/save` | Browse and modify virtual files |
| POST | `/api/fs/rename`, `/api/fs/delete`, `/api/fs/search` | Manage and search virtual entries |
| POST | `/api/concurrency/rw/{state,reset,start,stop,step}` | Run Readers–Writers simulation |
| POST | `/api/concurrency/dp/{state,reset,start,stop,step}` | Run Dining Philosophers simulation |

## Verification

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
python tests\api_tests.py
# Optional browser acceptance suite requires Playwright already available:
python tests\browser_tests.py
```

The build runs C unit assertions for the custom structures, all four schedulers and concurrency invariants. The API suite covers FCFS/RR compatibility, stack and heap order, filesystem operations, lock policies, deadlock detection and code-line instrumentation. Browser checks include heap arrows and the Concurrency Lab, but they require Playwright. See [TEST_RESULTS.md](TEST_RESULTS.md) for checks actually run.

## Limitations

The virtual filesystem does not persist across server restarts. Synchronization labs are deterministic models, not OS threads; critical sections have fixed durations. The HTTP service is intentionally single-threaded. Its small JSON reader handles the flat request objects used by this app rather than general JSON. Priority aging, multiple CPUs, blocking I/O, paging and memory allocation are not modeled.
