param([string]$Compiler = "", [switch]$SkipTests)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if (!$Compiler) {
    if (Test-Path 'tools/w64devkit/bin/g++.exe') { $Compiler = Join-Path $PSScriptRoot 'tools/w64devkit/bin/g++.exe' }
    elseif (Test-Path 'tools/llvm-mingw/bin/clang++.exe') { $Compiler = Join-Path $PSScriptRoot 'tools/llvm-mingw/bin/clang++.exe' }
    else { $Compiler = 'g++' }
}
New-Item -ItemType Directory -Force build | Out-Null
& $Compiler -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -Ithird_party -Isrc src/main.cpp src/core/simulation.cpp -o build/oscope.exe -lws2_32 -lcrypt32 -static
if ($LASTEXITCODE -ne 0) { throw 'Server compilation failed. Use a modern 64-bit MinGW-w64 compiler (GCC 12+ recommended).' }
& $Compiler -std=c++17 -O2 -Wall -Wextra -Ithird_party -Isrc tests/simulation_tests.cpp src/core/simulation.cpp -o build/simulation_tests.exe -static
if ($LASTEXITCODE -ne 0) { throw 'Test compilation failed.' }
New-Item -ItemType Directory -Force build/frontend | Out-Null
Copy-Item frontend/* build/frontend -Recurse -Force
if (!$SkipTests) {
    & ./build/simulation_tests.exe
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed.' }
    Write-Host 'Build and core tests passed. Run .\run.ps1'
} else {
    Write-Host 'Build complete; core test execution explicitly skipped. Run .\run.ps1'
}
