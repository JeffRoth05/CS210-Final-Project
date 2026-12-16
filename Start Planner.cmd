@echo off
setlocal
cd /d "%~dp0"
docker info >nul 2>&1
if errorlevel 1 (
  echo Start Docker Desktop in Linux containers mode and try again.
  pause
  exit /b 1
)
docker load -i "aztec-path-amd64.tar"
if errorlevel 1 goto failed
docker run --rm --platform linux/amd64 -p 127.0.0.1:8765:8765 aztec-path:local
if errorlevel 1 goto failed
exit /b 0
:failed
echo Docker could not launch the planner. See the message above.
pause
exit /b 1
