#requires -Version 5.1
# Runs tests/api_smoke.lua in a real Windows game instance and checks the log.
param(
    [string]$GameDir = $env:GAME_DIR,
    [int]$TimeoutSeconds = 45
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
if (-not $GameDir) {
    $candidates = @(@("C:\Games\GTAVCS20") | Where-Object { Test-Path (Join-Path $_ "gta_vcs.exe") })
    if ($candidates.Count -gt 0) { $GameDir = $candidates[0] }
    else { $GameDir = Read-Host "Path to GTAVCS20 folder" }
}
$Exe = Join-Path $GameDir "gta_vcs.exe"
if (-not (Test-Path $Exe)) { throw "gta_vcs.exe not found in: $GameDir" }
$ScriptsDir = Join-Path $GameDir "scripts"
$TestScript = Join-Path $ScriptsDir "zz_api_test.lua"
$LogPath = Join-Path $ScriptsDir "moonloader.log"
$Source = Join-Path $Root "tests\api_smoke.lua"
if (-not (Test-Path $Source)) { throw "Smoke test not found: $Source" }
if (Test-Path $TestScript) { throw "Refusing to overwrite existing $TestScript" }

Copy-Item $Source $TestScript
$proc = $null
try {
    $proc = Start-Process -FilePath $Exe -WorkingDirectory $GameDir -PassThru
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    $done = $false
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 500
        if (Test-Path $LogPath) {
            $text = Get-Content -Raw -Encoding UTF8 $LogPath -ErrorAction SilentlyContinue
            if ($text -match "API_TEST_DONE") { $done = $true; break }
        }
    }
    if (-not $done) { throw "Smoke test did not finish within $TimeoutSeconds seconds" }
    $text = Get-Content -Raw -Encoding UTF8 $LogPath
    $failLines = @($text -split "`r?`n" | Where-Object { $_ -match "API_TEST FAIL|Lua error \[API Test\]|SAFE_PATCH" })
    $doneLine = @($text -split "`r?`n" | Where-Object { $_ -match "API_TEST_DONE" }) | Select-Object -Last 1
    Write-Host $doneLine
    if ($failLines.Count -gt 0) {
        $failLines | ForEach-Object { Write-Host $_ }
        throw "Smoke test reported failures"
    }
    Write-Host "WINDOWS_SMOKE_DONE"
} finally {
    if ($proc -and -not $proc.HasExited) {
        try { $proc.CloseMainWindow() | Out-Null; Start-Sleep -Seconds 2 } catch {}
        if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
    }
    Remove-Item -Force -ErrorAction SilentlyContinue $TestScript
}
