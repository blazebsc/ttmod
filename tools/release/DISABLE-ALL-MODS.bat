@echo off
rem TTMod emergency off-switch. Put this file in your game folder (next to
rem MinecraftStoryMode.exe) and double-click it: all mods are parked and
rem safe-mode is turned on. The game itself is never touched.
cd /d "%~dp0"
if exist mods-off (
  echo mods-off\ already exists - mods look already disabled.
  echo If the game folder has a mods\ folder too, delete one of them first.
  pause
  exit /b 1
)
if exist mods (
  ren mods mods-off
  echo Parked mods\ as mods-off\.
)
if not exist config mkdir config
type nul > config\safe-mode
echo.
echo Safe mode is ON. Launch the game: it should start normally with no mods.
echo To turn mods back on, double-click ENABLE-MODS.bat.
pause
