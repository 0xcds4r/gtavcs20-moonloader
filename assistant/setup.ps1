#requires -Version 5.1
# Installs local voice tools into assistant\{tools,models,.venv} and writes config.json.
# Requires: git, cmake, C++ build tools (Visual Studio Build Tools or MinGW), Python 3, internet access.
$ErrorActionPreference = "Stop"

$Dir = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Dir
$StateDir = if ($env:VOICE_STATE_DIR) { $env:VOICE_STATE_DIR } else { Join-Path $env:TEMP "vcs_voice_assistant" }
$CacheDir = Join-Path $HOME ".cache/vcs-voice-assistant"
New-Item -ItemType Directory -Force -Path (Join-Path $Dir "tools"), (Join-Path $Dir "models"), $CacheDir | Out-Null

function Write-Step([string]$Text) { Write-Host $Text }

function Invoke-Native {
    param([string]$FilePath, [string[]]$Arguments = @(), [switch]$AllowFail)
    & $FilePath @Arguments | Out-Null
    $code = $LASTEXITCODE
    if ($code -ne 0 -and -not $AllowFail) {
        throw "Command failed ($code): $FilePath $($Arguments -join ' ')"
    }
    return $code
}

function Get-File([string]$Url, [string]$Destination) {
    if (Test-Path $Destination) { return }
    $tmp = "$Destination.tmp"
    Write-Host "  downloading $Url"
    Invoke-WebRequest -Uri $Url -OutFile $tmp -UseBasicParsing
    Move-Item -Force $tmp $Destination
}

# Locate system Python for creating the venv.
$BasePython = $null
$BasePythonArgs = @()
if ($env:PYTHON_BIN) {
    $BasePython = $env:PYTHON_BIN
} elseif (Get-Command py -ErrorAction SilentlyContinue) {
    $BasePython = "py"
    $BasePythonArgs = @("-3")
} elseif (Get-Command python -ErrorAction SilentlyContinue) {
    $BasePython = "python"
} else {
    throw "Python 3 was not found in PATH. Install Python 3 or set PYTHON_BIN."
}

Write-Step "[1/5] Python venv + edge-tts (fallback TTS)"
$VenvDir = Join-Path $Dir ".venv"
$VenvPy = Join-Path $VenvDir "Scripts\python.exe"
if (-not (Test-Path $VenvPy)) {
    Invoke-Native $BasePython ($BasePythonArgs + @("-m", "venv", $VenvDir)) | Out-Null
}
Invoke-Native $VenvPy @("-m", "pip", "install", "--quiet", "--upgrade", "pip", "wheel") | Out-Null
$edgeCode = Invoke-Native $VenvPy @("-m", "pip", "install", "--quiet", "edge-tts") -AllowFail
if ($edgeCode -ne 0) { Write-Host "  edge-tts install failed (optional fallback)" }

Write-Step "[2/5] whisper.cpp (STT)"
$WhisperDir = Join-Path $Dir "tools\whisper.cpp"
if (-not (Get-Command git -ErrorAction SilentlyContinue)) { throw "git was not found in PATH." }
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) { throw "cmake was not found in PATH." }
if (-not (Test-Path (Join-Path $WhisperDir ".git"))) {
    Invoke-Native git @("clone", "--depth", "1", "https://github.com/ggerganov/whisper.cpp", $WhisperDir) | Out-Null
}
$WhisperBuild = Join-Path $WhisperDir "build"
Invoke-Native cmake @("-S", $WhisperDir, "-B", $WhisperBuild,
    "-DCMAKE_BUILD_TYPE=Release", "-DWHISPER_BUILD_TESTS=OFF", "-DWHISPER_BUILD_SERVER=OFF") | Out-Null
$jobs = if ($env:NUMBER_OF_PROCESSORS) { $env:NUMBER_OF_PROCESSORS } else { "4" }
Invoke-Native cmake @("--build", $WhisperBuild, "--config", "Release", "-j", $jobs) | Out-Null
$WhisperCandidates = @(
    (Join-Path $WhisperBuild "bin\Release\whisper-cli.exe"),
    (Join-Path $WhisperBuild "bin\whisper-cli.exe"),
    (Join-Path $WhisperBuild "bin\Release\main.exe"),
    (Join-Path $WhisperBuild "bin\main.exe")
)
$WhisperExe = $WhisperCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $WhisperExe) {
    throw "whisper-cli.exe not found after build. Checked: $($WhisperCandidates -join ', ')"
}
Write-Host "  whisper cli: $WhisperExe"

Write-Step "[3/5] Whisper model (ggml-base.bin, ~148 MB)"
Get-File "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.bin" (Join-Path $Dir "models\ggml-base.bin")

Write-Step "[4/5] Piper Russian voice (ru_RU-irina-medium)"
$piperCode = Invoke-Native $VenvPy @("-m", "pip", "install", "--quiet", "piper-tts") -AllowFail
if ($piperCode -ne 0) { Write-Host "  piper-tts install failed; edge-tts/espeak fallback will be used" }
foreach ($ext in @("onnx", "onnx.json")) {
    Get-File "https://huggingface.co/rhasspy/piper-voices/resolve/main/ru/ru_RU/irina/medium/ru_RU-irina-medium.$ext" (Join-Path $Dir "models\ru_RU-irina-medium.$ext")
}

Write-Step "[5/5] config.json + check"
$ConfigPath = Join-Path $Dir "config.json"
if (-not (Test-Path $ConfigPath)) {
    $GameDir = $env:GAME_DIR
    if (-not $GameDir) {
        $GameDir = Read-Host "Path to GTAVCS20 folder (contains Data\)"
    }
    if (-not (Test-Path (Join-Path $GameDir "Data"))) {
        Write-Warning "Data folder not found under: $GameDir"
    }
    $Config = [ordered]@{
        bridge_url = "http://127.0.0.1:38765"
        game_dir = $GameDir
        data_dir = (Join-Path $GameDir "Data")
    }
    $Json = $Config | ConvertTo-Json
    [System.IO.File]::WriteAllText($ConfigPath, $Json, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host "  wrote $ConfigPath -> $GameDir"
}

$env:VOICE_AGENT_CWD = $Dir
Invoke-Native $VenvPy @((Join-Path $Dir "voice_loop.py"), "--check") | Out-Null
Write-Host ""
Write-Host "Done. Start the game, enable the mic checkbox in MoonLoader, then run:"
Write-Host "  `"$Dir\run.cmd`""
