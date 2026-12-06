@echo off
cd /d "%~dp0"
if not exist build\oscope*.exe powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1
if not exist build\oscope*.exe exit /b 1
start "" http://127.0.0.1:8080
powershell -NoProfile -ExecutionPolicy Bypass -File run.ps1 -Port 8080
pause
