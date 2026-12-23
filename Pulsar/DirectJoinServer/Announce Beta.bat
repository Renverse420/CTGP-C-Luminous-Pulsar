@echo off
rem Tells all players of one pack that a new beta is out: asks which pack, then for its number and what changed, then uploads its files and sends the message
rem (announce.ps1, README.md "New betas"), and puts the beta on GitHub for the Luminous & Classic Launcher (takes minutes for a full zip). Each pack's betas are found where they are made: Luminous Redux's in Desktop\Dolphin-x64\User\Load\Riivolution,
rem CTGP Classic's in Desktop\CLASSIC\User\Load\Riivolution
echo Which pack is the new beta for?
echo   1 = Luminous Redux   (Desktop\Dolphin-x64\User\Load\Riivolution)
echo   2 = CTGP Classic     (Desktop\CLASSIC\User\Load\Riivolution)
choice /C 12 /N /M "Press 1 or 2: "
if errorlevel 2 (set "PACK=Classic") else (set "PACK=Luminous")
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0announce.ps1" -Pack %PACK% %*
echo.
pause
