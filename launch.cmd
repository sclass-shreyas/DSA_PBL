@echo off
cd /d "%~dp0"
if not exist E:\OScope\build\oscope.exe powershell -NoProfile -ExecutionPolicy Bypass -File build.ps1
if not exist E:\OScope\build\oscope.exe exit /b 1
start "" http://127.0.0.1:8080
E:\OScope\build\oscope.exe 8080 frontend
pause
