<#
.SYNOPSIS
    Build the LVGL PC simulator with MSVC (cl.exe). No CMake, no SDL2.

.DESCRIPTION
    - Imports the MSVC environment from vcvars64.bat
    - Recompiles only changed .c files (incremental), links sim\lvgl_sim.exe

.PARAMETER Clean
    Delete obj\ and rebuild everything. Required after editing lv_conf.h.

.PARAMETER Run
    Launch the simulator when the build succeeds.

.EXAMPLE
    .\build.ps1
    .\build.ps1 -Clean
    .\build.ps1 -Run

.NOTE
    This file is intentionally ASCII-only: Windows PowerShell 5.1 reads
    .ps1 files as ANSI unless they carry a UTF-8 BOM, which would mangle
    any non-ASCII text and break parsing.
#>

[CmdletBinding()]
param(
    [switch]$Clean,
    [switch]$Run
)

$ErrorActionPreference = 'Stop'

$simDir  = Split-Path -Parent $MyInvocation.MyCommand.Path
$objDir  = Join-Path $simDir 'obj'
$exePath = Join-Path $simDir 'lvgl_sim.exe'
$rspFile = Join-Path $simDir 'sources.rsp'
$objRsp  = Join-Path $simDir 'objs.rsp'

# ---------------------------------------------------------------- 1. find MSVC
$vcvars = $null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere) {
    $vsPath = & $vswhere -latest -products * -property installationPath 2>$null
    if ($vsPath) {
        $cand = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
        if (Test-Path $cand) { $vcvars = $cand }
    }
}
if (-not $vcvars) {
    foreach ($base in @("${env:ProgramFiles(x86)}\Microsoft Visual Studio", "${env:ProgramFiles}\Microsoft Visual Studio")) {
        if (Test-Path $base) {
            $hit = Get-ChildItem $base -Recurse -Filter 'vcvars64.bat' -ErrorAction SilentlyContinue |
                   Select-Object -First 1
            if ($hit) { $vcvars = $hit.FullName; break }
        }
    }
}
if (-not $vcvars) {
    throw "vcvars64.bat not found. Install the 'Desktop development with C++' workload of Visual Studio Build Tools."
}

Write-Host "[1/4] MSVC env:" -ForegroundColor Cyan
Write-Host "      $vcvars" -ForegroundColor DarkGray

# Import the environment produced by vcvars64.bat into this session.
$cmdLine = '"' + $vcvars + '" >nul 2>&1 && set'
$envDump = & cmd.exe /c $cmdLine
foreach ($line in $envDump) {
    if ($line -match '^([^=]+)=(.*)$') {
        Set-Item -Path ("env:" + $matches[1]) -Value $matches[2] -ErrorAction SilentlyContinue
    }
}
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    throw "cl.exe still not found after importing vcvars64.bat"
}

# ---------------------------------------------------------------- 2. prepare
if ($Clean -and (Test-Path $objDir)) {
    Write-Host "[2/4] -Clean: removing obj\" -ForegroundColor Yellow
    Remove-Item $objDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $objDir | Out-Null

$sources = Get-Content -LiteralPath $rspFile -Encoding UTF8 |
           ForEach-Object { $_.Trim().Trim('"') } |
           Where-Object { $_ -ne '' }

Write-Host "[2/4] source files: $($sources.Count)" -ForegroundColor Cyan

# ---------------------------------------------------------------- 3. compile
$commonArgs = @(
    '/nologo', '/c', '/std:c11', '/utf-8', '/O2', '/W1', '/MD',
    '/I.', '/I..\LVGL\lvgl', '/I..\USER',
    '/D_CRT_SECURE_NO_WARNINGS', '/D_CRT_NONSTDC_NO_DEPRECATE'
)
# NOTE: /I. must come first so that sim\lv_conf.h wins over ..\LVGL\lv_conf.h
# (the latter is the firmware config with LV_USE_WINDOWS = 0).

$built = 0
$skipped = 0
$failed = @()

Push-Location $simDir
try {
    foreach ($s in $sources) {
        $full = Join-Path $simDir $s
        if (-not (Test-Path -LiteralPath $full)) { $failed += $s; continue }

        $objName = ($s -replace '^\.\.\\', '' -replace '[\\/]', '_') + '.obj'
        $objPath = Join-Path $objDir $objName

        if ((Test-Path -LiteralPath $objPath) -and
            ((Get-Item -LiteralPath $objPath).LastWriteTime -gt (Get-Item -LiteralPath $full).LastWriteTime)) {
            $skipped++
            continue
        }

        $out = & cl.exe @commonArgs "/Fo$objPath" $s 2>&1
        if ($LASTEXITCODE -ne 0) {
            $failed += $s
            Write-Host "  !! FAILED: $s" -ForegroundColor Red
            $out | Select-Object -First 25 | ForEach-Object { Write-Host "     $_" -ForegroundColor DarkRed }
        } else {
            $built++
            if (($built % 25) -eq 0) { Write-Host "      compiled $built ..." -ForegroundColor DarkGray }
        }
    }
}
finally {
    Pop-Location
}

Write-Host "[3/4] compiled=$built skipped=$skipped failed=$($failed.Count)" -ForegroundColor Cyan
if ($failed.Count -gt 0) {
    Write-Host ""
    Write-Host "*** COMPILE FAILED, not linking ***" -ForegroundColor Red
    exit 1
}

# ---------------------------------------------------------------- 4. link
$objs = Get-ChildItem -LiteralPath $objDir -Filter '*.obj' -File | ForEach-Object { '"' + $_.FullName + '"' }
[System.IO.File]::WriteAllLines($objRsp, $objs, [System.Text.Encoding]::ASCII)

$linkOut = & cl.exe /nologo /MD "/Fe$exePath" "@$objRsp" `
           /link user32.lib gdi32.lib gdiplus.lib winmm.lib shell32.lib 2>&1

if ($LASTEXITCODE -ne 0) {
    Write-Host "[4/4] *** LINK FAILED ***" -ForegroundColor Red
    $linkOut | Select-Object -First 40 | ForEach-Object { Write-Host "     $_" -ForegroundColor DarkRed }
    exit 1
}

Write-Host "[4/4] linked" -ForegroundColor Cyan
Write-Host ""
Write-Host "==================================================" -ForegroundColor Green
Write-Host "  BUILD OK  ->  $exePath" -ForegroundColor Green
Write-Host "==================================================" -ForegroundColor Green

if ($Run) {
    Write-Host "  launching simulator ..." -ForegroundColor Cyan
    Start-Process -FilePath $exePath -WorkingDirectory $simDir
}
