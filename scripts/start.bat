@echo off
rem start.bat - starts the VibeVoice server for SillyTavern on Windows: start.ps1
rem asks for the model the first time (saved in settings.txt), fetches what is
rem missing into models\, then runs the server until this window closes.
rem Arguments go to the server (--port N).
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0start.ps1" %*
pause
