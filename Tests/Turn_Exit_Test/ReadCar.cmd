@echo off
setlocal
cd /d "%~dp0"
set "run=route_%RANDOM%_%RANDOM%"
if exist "%run%.bin" goto fail
(
echo savebin %run%.bin, 08006000, A000
echo savebin %run%_check.bin, 08006000, A000
echo exit
) > "%run%.jlink"
"D:\Keil_v5\ARM\Segger\JLink.exe" -Device STM32F103C8 -If SWD -Speed 1000 -CommandFile "%run%.jlink"
if not exist "%run%.bin" goto fail
fc /b "%run%.bin" "%run%_check.bin" >nul
if errorlevel 1 goto fail
python -B export_route.py "%run%.bin"
if errorlevel 1 goto fail
echo SUCCESS - Capture complete. CSV saved.
pause
exit /b 0
:fail
echo Check failed. Keep the car powered on and share this window.
pause
exit /b 1

