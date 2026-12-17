@echo off
REM ===========================================================================
REM  build_windows.bat — one-command Windows build of the whole XFS ATM lab.
REM  Prerequisites: CMake + (Visual Studio Build Tools  OR  MinGW-w64).
REM  Run from a "x64 Native Tools Command Prompt for VS" (or any shell with
REM  cmake + a compiler on PATH).
REM ===========================================================================
setlocal
cmake -S . -B build || goto :err
cmake --build build --config Release || goto :err

echo.
echo ============================================================
echo  BUILD OK -> build\Release\
echo    xfs3x.dll            (the XFS device stack)
echo    atm.exe              (the native ATM application)
echo    issuer.exe  acquirer_switch.exe  atm_host_client.exe
echo    atm_demo.exe  async_demo.exe  audit_monitor.exe
echo ============================================================
echo.
echo  To run the ecosystem (each in its own window):
echo     start build\Release\issuer.exe 9100 A
echo     start build\Release\issuer.exe 9200 B
echo     start build\Release\acquirer_switch.exe 9000
echo     build\Release\atm.exe 80 4000000000000000 1234 ATM-01
echo     build\Release\audit_monitor.exe build\Release\audit.log
echo.
echo  (For the real Windows XFS registry instead of the INI, run as Admin:
echo     reg import xfs3x\setup\xfs_registry.reg )
goto :eof

:err
echo BUILD FAILED
exit /b 1
