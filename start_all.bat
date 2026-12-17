@echo off
REM ===========================================================================
REM  start_all.bat  —  ONE file to build (if needed) and launch EVERYTHING:
REM     Issuer A (9100) + Issuer B (9200) + Acquirer Switch (9000)
REM     + XFS4IoT server (8082) + the C# ATM GUI.
REM  Build machine == run machine. Double-click it, or run from the repo root.
REM  Prereqs: CMake, Visual Studio 2022 (Desktop C++), .NET 8 SDK.
REM ===========================================================================
setlocal
cd /d "%~dp0"

REM ---------- 1) build the native side if not already built ----------
set NATIVE=build\Release
if not exist "%NATIVE%\issuer.exe" if not exist "build\issuer.exe" (
  echo [build] native (DLLs + EXEs) ...
  cmake -S . -B build                          || goto :buildfail
  cmake --build build --config Release         || goto :buildfail
)
set NATIVE=build\Release
if not exist "%NATIVE%\issuer.exe" set NATIVE=build

REM ---------- 2) build the C# GUI if not already built ----------
set GUI=atm_gui_csharp\bin\Release\net8.0-windows
if not exist "%GUI%\AtmGui.exe" (
  echo [build] C# ATM GUI ...
  pushd atm_gui_csharp
  dotnet build -c Release                      || ( popd & goto :buildfail )
  popd
)

REM ---------- 3) assemble a single run\ folder ----------
if not exist run mkdir run
copy /Y "%NATIVE%\*.exe"             run       >nul
copy /Y "%NATIVE%\*.dll"             run       >nul
copy /Y "%NATIVE%\xfs_registry.ini"  run       >nul 2>nul
copy /Y "%NATIVE%\switch.conf"       run       >nul 2>nul
copy /Y "%NATIVE%\emv.conf"          run       >nul 2>nul
if not exist run\conf mkdir run\conf
copy /Y "%NATIVE%\conf\*"            run\conf   >nul 2>nul
copy /Y "%GUI%\*.exe"                run        >nul
copy /Y "%GUI%\*.dll"                run        >nul
copy /Y "%GUI%\*.json"               run        >nul

REM ---------- 4) launch every service + the GUI ----------
cd run
del /q issuer_*.db issuer_*.jrnl audit.log >nul 2>nul
echo [run] starting services...
start "Issuer A - BANK-A :9100"    issuer.exe 9100 A
start "Issuer B - BANK-B :9200"    issuer.exe 9200 B
start "Acquirer Switch :9000"      acquirer_switch.exe 9000
start "XFS4IoT Server :8082"       xfs4iot_server.exe
REM ---- device firmware controller: the SPs talk to THIS process over the bus ----
start "Device Firmware :9600"      device_firmware.exe 9600
set LAB_FIRMWARE=127.0.0.1:9600
timeout /t 2 >nul
echo [run] launching ATM GUI + interactive device console (LAB_FIRMWARE=%LAB_FIRMWARE%)...
start "ATM GUI"                    AtmGui.exe
start "XFS Device Console"    cmd /k device_console.exe

echo.
echo ============================================================
echo   Everything is running (each in its own window, live):
echo     Issuer A :9100   Issuer B :9200   Switch :9000
echo     XFS4IoT  :8082   Device Firmware :9600 (SPs talk to it over the bus)
echo     + the ATM GUI (with a device-log console)
echo.
echo   LOG FILES written in this run\ folder:
echo     switch.log            - the acquirer switch
echo     issuer_BANK-A.log     - issuer A     issuer_BANK-B.log - issuer B
echo     audit.log             - one line per transaction (for detection)
echo     xfs.log               - XFS device commands (dispenser/PIN/reader)
echo.
echo   TRIGGER DEVICES BY HAND:
echo     - the "XFS Device Console" window: type card / pin / dispense 80 /
echo       present / cashin 60 / tamper / door ... ('help' lists them all)
echo     - or the ATM GUI's "Device test" panel (buttons for each device/sensor)
echo   Run a one-shot demo in a window that stays open:
echo     ..\run_demo.bat atm_demo 80      (or devices_demo / async_demo)
echo.
echo   Press any key HERE to stop everything.
echo ============================================================
pause >nul

taskkill /f /im AtmGui.exe          >nul 2>nul
taskkill /f /im device_console.exe  >nul 2>nul
taskkill /f /im device_firmware.exe >nul 2>nul
taskkill /f /im issuer.exe          >nul 2>nul
taskkill /f /im acquirer_switch.exe >nul 2>nul
taskkill /f /im xfs4iot_server.exe  >nul 2>nul
echo Stopped.
goto :eof

:buildfail
echo.
echo [!] Build failed. Make sure these are installed and on PATH:
echo     - CMake
echo     - Visual Studio 2022 with the "Desktop development with C++" workload
echo     - .NET 8 SDK
exit /b 1
