# SPDX-License-Identifier: GPL-3.0-or-later

<#
.SYNOPSIS
    Records a multi-session PGO profile for Veshiru and merges it into veshiru-windows.profdata.

.DESCRIPTION
    Builds an instrumented Release veshiru.exe (VESHIRU_PGO_GENERATE), then launches it once per
    named session with LLVM_PROFILE_FILE pointing at that session's directory. Play the workload
    the session is for and close Veshiru normally, so the counters are written. The raw profiles
    are then merged and weight-balanced by tools/windows/merge-pgo-profiles.ps1.

    One session per workload keeps one long session from drowning out the others: for example
    -Session MarioKartWorld,OcarinaOfTime,Library. The merge script warns when a subsystem has no
    symbols, and fails with -StrictCoverage.

    Run it from the repository root with the same LLVM that tools/windows/install-llvm.ps1
    installs (LLVM_ROOT set), the way docs/CI.md describes the manual steps.

.EXAMPLE
    pwsh ./tools/windows/pgo-train.ps1 -Session MarioKartWorld,OcarinaOfTime,Library

.EXAMPLE
    pwsh ./tools/windows/pgo-train.ps1 -MergeOnly -ProfileRoot build/pgo-raw
#>
param(
    [string[]]$Session = @(),
    [string]$BuildDir = "build/pgo-instr",
    [string]$ProfileRoot = "build/pgo-raw",
    [string]$Output = "veshiru-windows.profdata",
    [switch]$SkipBuild,
    [switch]$MergeOnly,
    [switch]$StrictCoverage
)

$ErrorActionPreference = "Stop"

if (-not $MergeOnly -and $Session.Count -eq 0) {
    throw "Name the workloads to record with -Session (one directory per session), or pass -MergeOnly."
}
if (-not $MergeOnly) {
    $Names = $Session | ForEach-Object { $_.Trim() } | Where-Object { $_ -ne "" }
    if (($Names | Sort-Object -Unique).Count -ne $Names.Count) {
        throw "Session names must be unique: each one is a directory under $ProfileRoot."
    }
    foreach ($Name in $Names) {
        if ($Name -match '[\\/:*?"<>|]') {
            throw "Session name '$Name' has a character that is not valid in a directory name."
        }
    }
}

$MergeScript = Join-Path $PSScriptRoot "merge-pgo-profiles.ps1"
if (-not (Test-Path $MergeScript)) {
    throw "merge-pgo-profiles.ps1 is missing next to this script."
}

if (-not $MergeOnly) {
    if (-not $env:LLVM_ROOT) {
        throw "LLVM_ROOT is not set. Point it at the LLVM that tools/windows/install-llvm.ps1 installs."
    }
    $ClangCl = Join-Path $env:LLVM_ROOT "bin/clang-cl.exe"
    if (-not (Test-Path $ClangCl)) {
        throw "clang-cl.exe is not under LLVM_ROOT ($env:LLVM_ROOT)."
    }

    if (-not $SkipBuild) {
        Write-Host "Configuring the instrumented build in $BuildDir"
        cmake -S . -B $BuildDir -G Ninja `
            -DCMAKE_BUILD_TYPE=Release `
            "-DVESHIRU_PGO_GENERATE=$ProfileRoot" `
            "-DCMAKE_C_COMPILER=$ClangCl" `
            "-DCMAKE_CXX_COMPILER=$ClangCl" `
            "-DCMAKE_LINKER=$env:LLVM_ROOT/bin/lld-link.exe" `
            "-DCMAKE_AR=$env:LLVM_ROOT/bin/llvm-lib.exe"
        if ($LASTEXITCODE -ne 0) {
            throw "cmake configure failed."
        }
        Write-Host "Building veshiru"
        cmake --build $BuildDir --target veshiru --parallel
        if ($LASTEXITCODE -ne 0) {
            throw "cmake build failed."
        }
    }

    $Exe = Join-Path $BuildDir "bin/veshiru.exe"
    if (-not (Test-Path $Exe)) {
        throw "No instrumented veshiru.exe at $Exe. Build it, or pass -SkipBuild with the right -BuildDir."
    }

    foreach ($Name in $Names) {
        $Dir = Join-Path $ProfileRoot $Name
        New-Item -ItemType Directory -Force -Path $Dir | Out-Null
        # %m is the binary's signature and %p its process id, so several processes of one
        # session (a relaunch, veshiru-cmd) write side by side instead of overwriting each other.
        $env:LLVM_PROFILE_FILE = Join-Path $Dir "veshiru-%m-%p.profraw"
        Write-Host "`nRecording session '$Name'."
        Write-Host "Play the workload this session is for, then close Veshiru normally so the profile is written."
        $Process = Start-Process -FilePath $Exe -Wait -PassThru
        if ($Process.ExitCode -ne 0) {
            Write-Warning "Session '$Name' exited with code $($Process.ExitCode): its counters may be incomplete."
        }
        $Raw = @(Get-ChildItem -Path $Dir -Filter *.profraw -File -ErrorAction SilentlyContinue)
        if ($Raw.Count -eq 0) {
            throw "Session '$Name' wrote no .profraw file to $Dir. An instrumented build that is killed instead of closed writes none."
        }
        Write-Host "Session '$Name': $($Raw.Count) raw profile file(s), $([Math]::Round(($Raw | Measure-Object -Property Length -Sum).Sum / 1MB, 1)) MiB"
    }
    Remove-Item Env:\LLVM_PROFILE_FILE -ErrorAction SilentlyContinue
}

& $MergeScript -ProfileRoot $ProfileRoot -Output $Output -StrictCoverage:$StrictCoverage
if ($LASTEXITCODE -ne 0) {
    throw "merge-pgo-profiles.ps1 failed."
}
Write-Host "`nCommit $Output at the repository root when the audit above looks right."
