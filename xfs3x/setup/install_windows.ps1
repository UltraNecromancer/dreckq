<#
  install_windows.ps1 — set up the XFS 3.x lab on Windows.

  What it does:
    1. Imports the faithful XFS registry layout (HKLM\SOFTWARE\XFS...).
    2. Builds atm_demo.exe (and the SP DLL, if a compiler is available).

  Run from an *elevated* PowerShell (registry writes to HKLM need Admin):
    powershell -ExecutionPolicy Bypass -File setup\install_windows.ps1

  This only wires up the simulator in this repo. It references no vendor
  software and does not touch any real device.
#>

$ErrorActionPreference = "Stop"
$here    = Split-Path -Parent $MyInvocation.MyCommand.Path
$root    = Split-Path -Parent $here          # ...\xfs3x
$regFile = Join-Path $here "xfs_registry.reg"

function Assert-Admin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    $p  = New-Object Security.Principal.WindowsPrincipal($id)
    if (-not $p.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw "Run this from an elevated (Administrator) PowerShell — HKLM writes need Admin."
    }
}

Write-Host "== XFS Lab (Windows) setup ==" -ForegroundColor Cyan
Assert-Admin

# 1) import the XFS registry keys
Write-Host "[1/2] importing XFS registry layout from $regFile" -ForegroundColor Green
reg import "$regFile"
Write-Host "      HKLM\SOFTWARE\XFS\LOGICAL_SERVICES:" -ForegroundColor DarkGray
reg query "HKLM\SOFTWARE\XFS\LOGICAL_SERVICES"

# 2) build (prefer CMake; fall back to a direct MSVC compile)
Write-Host "[2/2] building the lab" -ForegroundColor Green
Push-Location $root
try {
    if (Get-Command cmake -ErrorAction SilentlyContinue) {
        cmake -S . -B build | Out-Host
        cmake --build build --config Release | Out-Host
        Write-Host "built with CMake -> build\Release\atm_demo.exe" -ForegroundColor Green
    } elseif (Get-Command cl -ErrorAction SilentlyContinue) {
        cl /EHsc /I include apps\atm_demo.cpp (Get-ChildItem src\*.cpp).FullName /Fe:atm_demo.exe | Out-Host
        Write-Host "built with MSVC -> atm_demo.exe" -ForegroundColor Green
    } else {
        Write-Warning "No cmake or cl found. Open a 'x64 Native Tools Command Prompt for VS' and run:"
        Write-Warning "  cl /EHsc /I include apps\atm_demo.cpp src\*.cpp /Fe:atm_demo.exe"
    }
} finally {
    Pop-Location
}

Write-Host "Done. Run atm_demo.exe — it will read the services from the registry." -ForegroundColor Cyan
