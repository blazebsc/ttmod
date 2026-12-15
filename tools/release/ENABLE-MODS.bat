@echo off
rem Turn TTMod mods back on (undo DISABLE-ALL-MODS.bat). Keep this file in
rem your game folder (next to MinecraftStoryMode.exe).
cd /d "%~dp0"
if exist config\safe-mode del config\safe-mode
if exist config\safe-mode.txt del config\safe-mode.txt
if exist mods-off (
  if exist mods (
    echo Both mods\ and mods-off\ exist - delete the folder you don't want first.
    pause
    exit /b 1
  )
  ren mods-off mods
  echo Restored mods\.
) else (
  echo No mods-off\ folder found - nothing parked to restore.
)
echo.
echo Mods are back on. Launch the game.
pause
