@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "JLINK_EXE="
if exist "D:\Keil_v5\ARM\Segger\JLink.exe" set "JLINK_EXE=D:\Keil_v5\ARM\Segger\JLink.exe"
if not defined JLINK_EXE if exist "C:\Program Files\SEGGER\JLink_V998\JLink.exe" set "JLINK_EXE=C:\Program Files\SEGGER\JLink_V998\JLink.exe"
if not defined JLINK_EXE if exist "C:\Users\Lenovo\Desktop\Code\Keil\Keil_environment\ARM\Segger\JLink.exe" set "JLINK_EXE=C:\Users\Lenovo\Desktop\Code\Keil\Keil_environment\ARM\Segger\JLink.exe"
if not defined JLINK_EXE goto fail
set "PY_EXE=python"
if exist "C:\Users\Lenovo\AppData\Local\Programs\Python\Python313\python.exe" set "PY_EXE=C:\Users\Lenovo\AppData\Local\Programs\Python\Python313\python.exe"
"%PY_EXE%" -B export_route.py --capture "%JLINK_EXE%"
if errorlevel 1 goto fail
echo SUCCESS - Capture complete.
pause
exit /b 0
:fail
echo Capture failed. Keep the car powered on and check the error above.
pause
exit /b 1
