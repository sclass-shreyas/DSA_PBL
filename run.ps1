param([int]$Port = 8080)
Set-Location $PSScriptRoot
if (!(Test-Path 'E:\OScope\build\oscope.exe')) { & ./build.ps1 }
Write-Host "Open http://127.0.0.1:$Port in your browser. Ctrl+C stops the server."
& 'E:\OScope\build\oscope.exe' $Port frontend
