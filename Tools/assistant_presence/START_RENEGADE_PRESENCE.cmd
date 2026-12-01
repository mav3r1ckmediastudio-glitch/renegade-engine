@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0START_RENEGADE_PRESENCE.ps1" %1
set "launchResult=%errorlevel%"
if not "%launchResult%"=="0" if /i not "%~1"=="-Startup" (
 echo.
 echo Renegade Living Core did not launch. See the message above.
 pause
)
exit /b %launchResult%
