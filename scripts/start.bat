@echo off
rem start.bat - starts the VibeVoice server for SillyTavern on Windows: the first
rem time it asks for the model (saved in settings.txt), then download.ps1 fetches
rem what is missing into models\, then the server runs until this window closes.
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0download.ps1"
if errorlevel 1 goto end
set MODEL=1.5B
for /f "usebackq tokens=1,* delims==" %%a in ("settings.txt") do if /i "%%a"=="model" set MODEL=%%b
set MODEL=%MODEL: =%
"%~dp0bin\st-vibevoice-server.exe" --model %MODEL% %*
:end
pause
