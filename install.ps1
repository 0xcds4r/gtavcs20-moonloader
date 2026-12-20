#requires -Version 5.1
# Installs moonloader.dll into <GTAVCS20>\plugins and prepares <GTAVCS20>\scripts.
param(
    [string]$GameDir = $env:GAME_DIR,
    [string]$DllPath = "",
    [switch]$NoExamples,
    [switch]$Force
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $DllPath) { $DllPath = Join-Path $Root "moonloader.dll" }
if (-not (Test-Path $DllPath)) {
    throw "moonloader.dll not found: $DllPath. Build the plugin first or pass -DllPath."
}
if (-not $GameDir) {
    $candidates = @("C:\Games\GTAVCS20")
    $pf86 = ${env:ProgramFiles(x86)}
    if ($pf86) {
        $candidates += (Join-Path $pf86 "Steam\steamapps\common\GTA Vice City Stories")
    }
    $candidates = @($candidates | Where-Object { $_ -and (Test-Path (Join-Path $_ "gta_vcs.exe")) })
    if ($candidates.Count -gt 0) {
        $GameDir = $candidates[0]
    } else {
        $GameDir = Read-Host "Path to GTAVCS20 folder (contains gta_vcs.exe)"
    }
}
if (-not (Test-Path (Join-Path $GameDir "gta_vcs.exe"))) {
    throw "gta_vcs.exe not found in: $GameDir"
}

$PluginsDir = Join-Path $GameDir "plugins"
$ScriptsDir = Join-Path $GameDir "scripts"
New-Item -ItemType Directory -Force -Path $PluginsDir, $ScriptsDir | Out-Null

$TargetDll = Join-Path $PluginsDir "moonloader.dll"
if ((Test-Path $TargetDll) -and -not $Force) {
    # Still replace atomically; -Force is accepted for symmetry.
    Write-Host "Replacing existing $TargetDll"
}
$TempDll = Join-Path $PluginsDir ".moonloader.dll.tmp"
Copy-Item -Force $DllPath $TempDll
Move-Item -Force $TempDll $TargetDll
$LoaderDir = Split-Path -Parent $DllPath
foreach ($extra in @("libmpg123-0.dll", "libmpg123-0-orig.dll")) {
    foreach ($base in @($LoaderDir, $Root)) {
        $candidate = Join-Path $base $extra
        if (Test-Path $candidate) {
            Copy-Item -Force $candidate (Join-Path $GameDir $extra)
            break
        }
    }
}

if (-not $NoExamples) {
    foreach ($example in @("hello.lua", "imgui.lua")) {
        $destination = Join-Path $ScriptsDir $example
        if (Test-Path $destination) { continue }
        foreach ($folder in @("examples", "scripts")) {
            $source = Join-Path (Join-Path $Root $folder) $example
            if (Test-Path $source) {
                Copy-Item -Force $source $destination
                break
            }
        }
    }
}

Write-Host "Installed moonloader.dll -> $TargetDll"
Write-Host "Scripts directory        -> $ScriptsDir"
Write-Host "Start the game and press F1 to open the MoonLoader console."
