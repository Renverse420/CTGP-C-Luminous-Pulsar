@echo off
rem Tells all players that a new beta is out: asks for its number and what changed, then uploads its files and sends the message (announce.ps1, README.md "New betas")
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0announce.ps1" %*
echo.
pause
