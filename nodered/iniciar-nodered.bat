@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0iniciar-nodered.ps1" %*
if errorlevel 1 pause
