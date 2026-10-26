@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0iniciar-broker.ps1" %*
if errorlevel 1 pause
