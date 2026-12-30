# Verification results

Verified from the repository checkout on Windows with the bundled LLVM-MinGW compiler.

## Passed

- `build.ps1` compiled the C11 server and test executable with `-Wall -Wextra -Werror`.
- The C unit suite passed **356 assertions**, including scheduler ordering, heap tie-breaking and arbitrary removal, linked queue head/tail removal, circular queue wraparound/growth, and concurrency invariants.
- `tests/api_tests.py` passed **248 HTTP requests**, including malformed and duplicate JSON keys, numeric validation, exact FCFS/Round Robin timelines, file-system operations, and concurrency state.
- `tests/browser_tests.py` passed desktop, scheduling, window-control, synchronization-lab, and responsive-layout checks with no JavaScript errors.
- `node --check frontend/app.js` and Python test-source compilation passed.

## Environment limits

- CMake is not installed or available on `PATH`, so the optional CMake build and CTest path could not be run here.
