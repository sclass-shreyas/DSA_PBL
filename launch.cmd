@echo off
cd /d E:\OScope
start "" http://127.0.0.1:8080
powershell -NoProfile -ExecutionPolicy Bypass -File E:\OScope\run.ps1 -Port 8080
pause
