# Verification results

Executed on **29 November 2026**, Windows x64, in this workspace.

## Build

- **PASS:** C++17 server and standalone core-test executable compiled using LLVM-MinGW clang 23.1.6, `-O2 -Wall -Wextra`.
- **PASS:** `powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1 -SkipTests` completed and copied frontend assets.
- **PASS:** Compiled `build/oscope.exe` starts, binds loopback, and serves both frontend and JSON API.
- **PASS:** Running from the build directory serves its packaged frontend (HTTP 200).
- Import inspection shows Windows/UCRT system DLLs only; no separate compiler-runtime DLL deployment is needed on Windows 10/11.
- CMake configuration is supplied but **was not executed**; the PowerShell build path was the path actually verified.

## HTTP integration suite — PASS

Command: `python tests/api_tests.py`

Result: **168 requests passed** against the actual compiled server, including:

- Exact FCFS history: `101 101 101 101 101 102 102 102 103 103 103 103`.
- Exact RR quantum-2 history: `101 101 102 102 103 103 101 101 102 103 103 101`.
- Completed PCB retention, completion counts, and scheduler-change/reset restrictions.
- Malformed JSON, missing/wrongly typed fields, fractions/booleans/oversized integers, invalid names, burst and quantum bounds, unknown/already-killed PIDs, content-type and origin checks.
- Concurrent process creation and tick requests: unique IDs, 40 elapsed ticks and 20 completed workloads.
- Circular queue full state, front/rear wraparound, logical order, middle removal, vacated slots, capacity growth from 8 to 16 without losing PIDs, and empty behavior.
- Linked queue middle/rear/front removal and empty front/rear pointers.
- Ready/running process termination, CPU release, idle ticks, process creation during execution, first execution/waiting times and repeated reset.
- Same-server static frontend delivery.

## Browser acceptance suite — PASS

Command: `python tests/browser_tests.py`

Tested with Playwright Chromium against its own actual C++ server:

- Inspector opens without creating a workload; demo starts paused.
- Exact FCFS and RR timelines after single stepping.
- Play/pause freezes subsequent execution; step advances exactly one tick.
- Queue slots and backend state agree.
- Calculator addition, multiplication, division-by-zero handling and continued use after its workload terminates.
- Editor input and clear.
- Terminal `help`, `ps`, `create`, `kill`, `status`, `clear`.
- File Explorer's explicit Phase 1 placeholder.
- PCB selection, kill controls, and genuine engine event display.
- Minimize/restore, maximize/restore, close/terminate, and dragging beyond the viewport remains clamped.
- An old window closed after reset cannot kill a reused PID.
- User-provided markup is displayed as text, not interpreted as HTML.
- Primary controls remain in view at 1366×768 and 1024×768.
- **No JavaScript page errors.**

The final 1366×768 screenshot was visually inspected. The inspector's explanatory line is fully visible after increasing its default height to 630 px. Screenshots: `tests/artifacts/desktop.png`, `tests/artifacts/processes.png`.

## Standalone C++ unit suite — execution blocked

`tests/simulation_tests.cpp` compiles successfully into `build/simulation_tests.exe`, but Windows application control rejected its execution with **“An Application Control policy has blocked this file.”** Its assertions therefore **must not be reported as passed**. No security policy was disabled or changed. The HTTP and browser suites above execute the same simulation engine through the permitted server executable and verify its public behavior and exposed queue internals.

The core suite additionally contains detailed per-tick invariants, direct queue operations, stress scheduling and history-limit checks; those standalone assertions remain unexecuted here. The 2,000-tick/500-event truncation limits were reviewed in code but were not reached in the HTTP/browser runs.

The initial compiler distribution's self-extracting installer was also rejected by Windows. A separately packaged LLVM-MinGW ZIP distribution was used successfully instead; the blocked installer and downloaded archives were removed after setup.

## Fixed during verification

- Reset now recreates the circular queue at its initial eight-slot capacity, rather than retaining capacity grown by a previous workload.
- Inspector height increased to avoid clipping its bottom explanation at the target laptop resolution.
- The browser test minimizes the inspector before using desktop icons it covers after a viewport resize, matching normal desktop interaction.

All test servers were stopped after verification. Double-click `launch.cmd` to start the demonstration.
