# Verification results

Run on **6 December 2026**, Windows x64, on `oscope-c-backend`. Build output is directed to `E:\OScope`.

## C11 build and core tests — PASS

Command: `powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1`

- C server and unit-test executable compile with bundled LLVM-MinGW Clang using `-std=c11 -O2 -Wall -Wextra -Werror`.
- **153 C assertions passed** for stack/heap operations, FCFS/LIFO/Priority ordering, reset, Readers–Writers lock exclusivity and policy behavior, controlled Dining Philosophers deadlock, and resource-order fork safety.
- Executables: `E:\OScope\build\oscope.exe` and `E:\OScope\build\simulation_tests.exe`.

## HTTP integration suite — PASS

Command: `python tests\api_tests.py`

- **243 HTTP requests passed** against the C server.
- Existing FCFS/RR timelines, validation, process lifecycle, concurrent requests and static serving.
- LIFO and Priority order, heap state and heapify swap traces.
- Virtual folders/files, duplicate and traversal rejection, content save/read, search, rename, delete and storage state.
- Readers–Writers preference policies, waiting queues, shared/exclusive locks and active code-line metadata.
- Dining Philosophers naive wait-for cycle, resource-order deadlock avoidance, fork ownership, meal progress and code-line metadata.

## Frontend and environment

- `node --check frontend\app.js` passed. Browser test source parsed successfully.
- Browser acceptance tests, including heap-arrow and Concurrency Lab checks, could not run because Python Playwright is not installed (`ModuleNotFoundError`). No visual browser test is claimed.
- CMake configure/build could not run because CMake is unavailable in PATH. The PowerShell C11 build path was verified.
