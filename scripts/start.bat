@echo off
rem start.bat - starts the VibeVoice server for SillyTavern on Windows: the first
rem time it asks for the model (saved in settings.txt), then download.ps1 fetches
rem what is missing into models\, then the server runs until this window closes.
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0download.ps1"
if errorlevel 1 goto end
rem The key as download.ps1 reads it: spaces around "model" and the value ignored.
set MODEL=1.5B
for /f "usebackq tokens=1,* delims==" %%a in ("settings.txt") do (
    set KEY=%%a
    call set KEY=%%KEY: =%%
    call :model "%%b"
)
set MODEL=%MODEL: =%
"%~dp0bin\st-vibevoice-server.exe" --model %MODEL% %*
:end
pause
goto :eof

:model
if /i "%KEY%"=="model" set MODEL=%~1
goto :eof
