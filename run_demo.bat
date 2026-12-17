@echo off
REM ===========================================================================
REM  run_demo.bat [name] [args...]  —  run a one-shot demo in a window that
REM  STAYS OPEN so you can read the output (they normally close instantly).
REM  Examples:
REM     run_demo.bat device_console     <-- INTERACTIVE: type card/pin/dispense/tamper...
REM     run_demo.bat atm_demo 80
REM     run_demo.bat devices_demo
REM     run_demo.bat async_demo
REM     run_demo.bat emv_demo 80
REM     run_demo.bat keyceremony_demo
REM  (all of these need no server. The device trace is also written to xfs.log.)
REM  device_console lets you fire each device/sensor by hand: type 'help' inside it.
REM ===========================================================================
setlocal
cd /d "%~dp0"
set BIN=build\Release
if not exist "%BIN%\atm_demo.exe" set BIN=build
set NAME=%1
if "%NAME%"=="" set NAME=atm_demo
if not exist "%BIN%\%NAME%.exe" (
  echo Not found: %BIN%\%NAME%.exe
  echo Try:  run_demo.bat atm_demo 80  ^|  devices_demo  ^|  async_demo  ^|  emv_demo 80  ^|  keyceremony_demo
  pause & exit /b 1
)
pushd "%BIN%"
echo ============================================================
echo  Running %NAME%.exe %2 %3 %4 %5
echo ============================================================
"%NAME%.exe" %2 %3 %4 %5
echo.
echo ============================================================
echo  [%NAME% finished] The device trace above is also in xfs.log
echo  Press any key to close this window.
echo ============================================================
pause >nul
popd
