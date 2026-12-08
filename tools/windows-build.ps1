<#
 Build Doom Legacy 2.x like CI does and install it into the test folder.
 Run from PowerShell in the repo (any folder inside it):
     powershell -ExecutionPolicy Bypass -File tools\windows-build.ps1 [-Dest C:\doomlegacy-windows] [-Msys C:\msys64] [-Pull]
 Needs MSYS2 (https://www.msys2.org). It drives MSYS2's UCRT64 environment for you, so you do
 not need to open an MSYS2 shell. First run installs packages (a few minutes).
#>
param(
    [string]$Dest = "C:\doomlegacy-windows",
    [string]$Msys = "",
    [switch]$Pull
)
$ErrorActionPreference = "Stop"

$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

if (-not $Msys) {
    foreach ($c in "C:\msys64", "C:\msys2", "$env:USERPROFILE\msys64", "D:\msys64") {
        if (Test-Path "$c\usr\bin\bash.exe") { $Msys = $c; break }
    }
}
if (-not $Msys -or -not (Test-Path "$Msys\usr\bin\bash.exe")) {
    Write-Host "MSYS2 not found. Install it from https://www.msys2.org (default C:\msys64) or pass -Msys <path>." -ForegroundColor Red
    exit 1
}

if ($Pull) {
    git -C $Repo pull
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

New-Item -ItemType Directory -Force -Path $Dest | Out-Null
$Dest = (Resolve-Path $Dest).Path

# Windows path -> MSYS path (C:\a\b -> /c/a/b)
function ToMsys([string]$p) { $d = $p.Substring(0,1).ToLower(); "/$d" + ($p.Substring(2) -replace '\\','/') }
$repoM = ToMsys $Repo
$destM = ToMsys $Dest

$env:MSYSTEM = "UCRT64"
$env:CHERE_INVOKING = "1"
& "$Msys\usr\bin\bash.exe" -lc "cd '$repoM' && bash tools/windows-build.sh '$destM'"
if ($LASTEXITCODE -ne 0) {
    Write-Host "Build failed (exit $LASTEXITCODE)." -ForegroundColor Red
    exit $LASTEXITCODE
}
Write-Host "Installed to $Dest" -ForegroundColor Green
