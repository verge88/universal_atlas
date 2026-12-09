@echo off
cd /d "%~dp0"
UniversalAtlas.exe --safe-mode
if errorlevel 1 pause
