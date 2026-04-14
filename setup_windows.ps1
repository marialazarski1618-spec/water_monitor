# setup_windows.ps1 - Water Level Monitor build script for Windows 11
#
# HOW TO RUN THIS SCRIPT:
#   1. Open the Start Menu, search for "PowerShell", right-click it,
#      and choose "Run as Administrator" (only needed the first time,
#      to install WSL2 - subsequent runs do not need Administrator)
#   2. In the blue PowerShell window, type:
#        Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser
#      and press Enter, then type Y and press Enter
#   3. Unblock this script file (only needed once):
#        Unblock-File -Path .\setup_windows.ps1
#   4. Navigate to this folder, e.g.:
#        cd C:\Users\YourName\Downloads\water_monitor
#   5. Run:
#        .\setup_windows.ps1

$ErrorActionPreference = "Stop"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path

function Write-Info { Write-Host "[setup] $args" -ForegroundColor Green  }
function Write-Warn { Write-Host "[setup] $args" -ForegroundColor Yellow }
function Write-Fail { Write-Host "[setup] $args" -ForegroundColor Red; exit 1 }

Write-Host ""
Write-Info "Water Level Monitor - Windows setup"
Write-Host ""

# -- Step 1: Check WSL2 is installed -------------------------------------------
#
# WSL2 (Windows Subsystem for Linux) lets Windows run a full Linux environment
# in the background. We use it because the Raspberry Pi build tools are
# designed for Linux/macOS. On Windows 11 it is a built-in feature that just
# needs to be switched on.

$wslPresent = $false
try {
    $null = wsl --status 2>&1
    $wslPresent = $true
} catch { }

if (-not $wslPresent) {
    $identity  = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = [Security.Principal.WindowsPrincipal]$identity
    $isAdmin   = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

    if (-not $isAdmin) {
        Write-Warn "WSL2 is not installed yet and must be installed as Administrator."
        Write-Warn ""
        Write-Warn "Please:"
        Write-Warn "  1. Close this window"
        Write-Warn "  2. Right-click the PowerShell icon and choose 'Run as Administrator'"
        Write-Warn "  3. Navigate back to this folder and run .\setup_windows.ps1 again"
        exit 1
    }

    Write-Info "Installing WSL2 and Ubuntu - this will take a few minutes..."
    wsl --install -d Ubuntu
    Write-Host ""
    Write-Warn "WSL2 installed. You must restart your computer now."
    Write-Warn ""
    Write-Warn "After restarting:"
    Write-Warn "  1. Ubuntu will open automatically and ask you to choose a"
    Write-Warn "     Linux username and password."
    Write-Warn "     These can be anything - they are only used inside Linux."
    Write-Warn "  2. Once you see a dollar-sign prompt, close that window."
    Write-Warn "  3. Run setup_windows.ps1 again."
    exit 0
}

# -- Step 2: Check Ubuntu has been configured ----------------------------------

$wslReady = $false
try {
    $test = (wsl -d Ubuntu --exec bash -c "echo ready") 2>&1
    $wslReady = ($test.Trim() -eq "ready")
} catch { }

if (-not $wslReady) {
    Write-Warn "Ubuntu is installed but its first-time setup is not complete."
    Write-Warn ""
    Write-Warn "Please:"
    Write-Warn "  1. Open the Start Menu and search for 'Ubuntu'"
    Write-Warn "  2. Open it - it will ask you to choose a Linux username and password"
    Write-Warn "     (these can be anything; they are only used inside Linux)"
    Write-Warn "  3. Wait until you see a dollar-sign prompt, then close the window"
    Write-Warn "  4. Run setup_windows.ps1 again"
    exit 0
}

Write-Info "WSL2 and Ubuntu are ready."

# -- Step 3: Convert the Windows project path to a WSL (Linux) path ------------
#
# Files on your Windows drive (e.g. C:\Users\...) are accessible inside WSL
# at /mnt/c/Users/...   The wslpath tool does the conversion.

$winPath   = $ScriptDir.Replace('\', '/')
$wslScriptDir = (wsl -d Ubuntu wslpath -u $winPath) 2>&1

if (-not $wslScriptDir -or $wslScriptDir -notmatch "^/") {
    Write-Fail "Could not convert project path to WSL format. Got: $wslScriptDir"
}

Write-Info "Project path inside WSL: $wslScriptDir"

# -- Step 4: Run setup.sh inside WSL -------------------------------------------

Write-Info "Handing off to setup.sh inside Ubuntu..."
Write-Host ""
wsl -d Ubuntu bash -c "cd '$wslScriptDir' && chmod +x setup.sh && ./setup.sh"

# -- Step 5: Report the firmware location --------------------------------------

$uf2 = Join-Path $ScriptDir "build\water_monitor.uf2"
if (Test-Path $uf2) {
    Write-Host ""
    Write-Info "========================================================="
    Write-Info "  Build complete!  Firmware is at:"
    Write-Info "    $uf2"
    Write-Info ""
    Write-Info "  HOW TO FLASH:"
    Write-Info "    1. Hold the BOOTSEL button on the Pico"
    Write-Info "    2. Plug in the USB cable, then release BOOTSEL"
    Write-Info "    3. A drive called RPI-RP2 appears in File Explorer"
    Write-Info "    4. Drag and drop water_monitor.uf2 onto that drive"
    Write-Info "    The drive disappears on its own when done."
    Write-Info ""
    Write-Info "  HOW TO MONITOR SERIAL OUTPUT:"
    Write-Info "    1. Install PuTTY from https://putty.org (free)"
    Write-Info "    2. Open Device Manager, expand Ports (COM and LPT)"
    Write-Info "       Note the COM number shown for the Pico, e.g. COM3"
    Write-Info "    3. Open PuTTY, set Connection type to Serial"
    Write-Info "       Serial line: COM3   Speed: 115200   then click Open"
    Write-Info "========================================================="
}
