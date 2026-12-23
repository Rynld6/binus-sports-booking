@echo off
cd /d "%~dp0"
if exist C:\msys64\ucrt64\bin\gcc.exe set "PATH=C:\msys64\ucrt64\bin;%PATH%"
gcc -static -O2 server.c -o booking_web.exe -lws2_32
if errorlevel 1 (
  echo Kompilasi gagal. Pastikan gcc terpasang.
  pause
  exit /b 1
)
start "" http://localhost:8080
booking_web.exe 8080
pause
