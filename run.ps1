param([int]$Port = 8080)
Set-Location $PSScriptRoot
if (!(Get-ChildItem 'E:\OScope\build\oscope*.exe' -ErrorAction SilentlyContinue)) { & ./build.ps1 }
$ServerExe = Get-ChildItem 'E:\OScope\build\oscope*.exe' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
Write-Host "Open http://127.0.0.1:$Port in your browser. Ctrl+C stops the server."
& $ServerExe.FullName $Port frontend
