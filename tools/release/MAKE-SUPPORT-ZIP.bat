@echo off
rem TTMod support bundle: logs + config + mod list -> Desktop\TTMod-Support.zip
rem Keep this file in your game folder (next to MinecraftStoryMode.exe),
rem double-click it, and attach the zip when asking for help.
cd /d "%~dp0"
set "OUT=%USERPROFILE%\Desktop\TTMod-Support.zip"
if exist ttmod.exe (
  ttmod.exe mods list . > "%TEMP%\ttmod-modlist.txt" 2>nul
) else (
  dir /b mods > "%TEMP%\ttmod-modlist.txt" 2>nul
)
tar -czf "%OUT%" logs/ttmod.log logs/ttmod.exit.log config/mods.json config/profiles.json "%TEMP%\ttmod-modlist.txt" 2>nul
if errorlevel 1 (
  echo tar failed - zipping just the logs with PowerShell instead.
  powershell -NoProfile -Command "Compress-Archive -Path 'logs\ttmod.log','logs\ttmod.exit.log','config\mods.json' -DestinationPath '%OUT%' -Force"
)
echo.
echo Support zip written to: %OUT%
echo Attach it when asking for help, and say in one sentence what went wrong.
pause
