param([string]$Compiler = "", [switch]$SkipTests)
$ErrorActionPreference = 'Stop'
$BuildRoot = Join-Path $PSScriptRoot 'build'
$FrontendOutput = Join-Path $BuildRoot 'frontend'
Set-Location $PSScriptRoot
if (!$Compiler) {
    $DetectedCompiler = Get-Command clang, gcc -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($DetectedCompiler) { $Compiler = $DetectedCompiler.Source }
    elseif (Test-Path 'tools/llvm-mingw/bin/clang.exe') { $Compiler = Join-Path $PSScriptRoot 'tools/llvm-mingw/bin/clang.exe' }
    else { throw 'No C compiler found. Install Clang or GCC, or pass -Compiler <path>.' }
}
New-Item -ItemType Directory -Force $BuildRoot | Out-Null
$RunningServers = Get-CimInstance Win32_Process -ErrorAction SilentlyContinue | Where-Object { $_.ExecutablePath -like (Join-Path $BuildRoot 'oscope*.exe') } | Select-Object -ExpandProperty ExecutablePath
$ServerExe = @('oscope.exe','oscope-next.exe','oscope-next2.exe','oscope-next3.exe') | ForEach-Object { Join-Path $BuildRoot $_ } | Where-Object { $_ -notin $RunningServers } | Select-Object -First 1
if (!$ServerExe) { throw 'All available OScope executable names are currently running.' }
& $Compiler -std=c11 -O2 -Wall -Wextra -Werror -Isrc src/main.c src/core/request_json.c src/core/simulation.c src/core/filesystem.c src/core/concurrency.c src/structures/structures.c -o $ServerExe -lws2_32
if ($LASTEXITCODE -ne 0) { throw "C11 server compilation failed with exit code $LASTEXITCODE using '$Compiler'." }
& $Compiler -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/simulation_tests.c src/core/simulation.c src/core/filesystem.c src/core/concurrency.c src/structures/structures.c -o (Join-Path $BuildRoot 'simulation_tests.exe')
if ($LASTEXITCODE -ne 0) { throw "Test compilation failed with exit code $LASTEXITCODE using '$Compiler'." }
New-Item -ItemType Directory -Force $FrontendOutput | Out-Null
Copy-Item frontend/* $FrontendOutput -Recurse -Force
if (!$SkipTests) {
    & (Join-Path $BuildRoot 'simulation_tests.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed.' }
    Write-Host "C11 build and core tests passed: $ServerExe. Run .\run.ps1"
} else {
    Write-Host 'Build complete; core test execution explicitly skipped. Run .\run.ps1'
}
