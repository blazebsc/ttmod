@echo off
rem ttmodw.bat — project-local ttmod CLI launcher (no PATH install).
setlocal
set "DIR=%~dp0"
set "VER=0"
if exist "%DIR%.ttmod\ttmod-version" set /p VER=<"%DIR%.ttmod\ttmod-version"
set "BIN="
if defined TTMOD_CLI set "BIN=%TTMOD_CLI%"
if not defined BIN if exist "%DIR%ttmod.exe" set "BIN=%DIR%ttmod.exe"
if not defined BIN if exist "%USERPROFILE%\.cache\ttmod\%VER%\ttmod.exe" set "BIN=%USERPROFILE%\.cache\ttmod\%VER%\ttmod.exe"
if not defined BIN (
  set "DEST=%USERPROFILE%\.cache\ttmod\%VER%"
  if not exist "%DEST%" mkdir "%DEST%"
  powershell -NoProfile -Command "Invoke-WebRequest -Uri 'https://github.com/blazebsc/ttmod/releases/download/v%VER%/ttmod-cli-%VER%-windows-x64.exe' -OutFile '%DEST%\ttmod.exe'"
  set "BIN=%DEST%\ttmod.exe"
)
"%BIN%" %*
endlocal
