@echo off
REM ===========================================================================
REM  run_gui.bat  —  assemble a run\ folder and launch the ATM GUI + backend.
REM  Prereqs: native built (cmake) and GUI built (dotnet). Run from repo root.
REM  Build machine == run machine, so nothing is copied off this machine.
REM ===========================================================================
setlocal

set NATIVE=build\Release
if not exist "%NATIVE%\issuer.exe" set NATIVE=build
set GUI=atm_gui_csharp\bin\Release\net8.0-windows

if not exist "%NATIVE%\issuer.exe" (
  echo [!] Native not built. Run:  cmake -S . -B build ^&^& cmake --build build --config Release
  exit /b 1
)
if not exist "%GUI%\AtmGui.exe" (
  echo [!] GUI not built. Run:  cd atm_gui_csharp ^&^& dotnet build -c Release
  exit /b 1
)

if not exist run mkdir run
copy /Y "%NATIVE%\*.exe"            run       >nul
copy /Y "%NATIVE%\*.dll"            run       >nul
copy /Y "%NATIVE%\xfs_registry.ini" run      >nul 2>nul
copy /Y "%NATIVE%\switch.conf"     run       >nul 2>nul
if not exist run\conf mkdir run\conf
copy /Y "%NATIVE%\conf\*"          run\conf   >nul 2>nul
copy /Y "%GUI%\*.exe"              run        >nul
copy /Y "%GUI%\*.dll"              run        >nul
copy /Y "%GUI%\*.json"             run        >nul

cd run
del /q issuer_*.db issuer_*.jrnl audit.log >nul 2>nul
echo Starting issuer + switch...
start "issuer"  issuer.exe 9100 A
start "switch"  acquirer_switch.exe 9000
timeout /t 2 >nul
echo Launching ATM GUI...
start "ATM GUI" AtmGui.exe

echo.
echo The ATM GUI + backend are running. Press any key here to stop them.
pause >nul
taskkill /f /im AtmGui.exe          >nul 2>nul
taskkill /f /im issuer.exe          >nul 2>nul
taskkill /f /im acquirer_switch.exe >nul 2>nul
echo Stopped.
