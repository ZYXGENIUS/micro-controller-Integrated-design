@echo off
setlocal
cd /d "%~dp0" || exit /b 1
python -B export_route.py --capture "D:\Keil_v5\ARM\Segger\JLink.exe"
if errorlevel 1 goto fail
echo SUCCESS - Capture complete.
pause
exit /b 0
:fail
echo Capture failed. Keep the car powered on and check the error above.
pause
exit /b 1
