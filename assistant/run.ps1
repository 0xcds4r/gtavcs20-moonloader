#requires -Version 5.1
param([Parameter(ValueFromRemainingArguments = $true)] [string[]]$Rest)

$ErrorActionPreference = "Stop"
$Dir = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $env:VOICE_AGENT_CWD) { $env:VOICE_AGENT_CWD = $Dir }
if (-not $env:VOICE_STATE_DIR) {
    $env:VOICE_STATE_DIR = Join-Path $env:TEMP "vcs_voice_assistant"
}
$Script = Join-Path $Dir "voice_loop.py"
$VenvPy = Join-Path $Dir ".venv\Scripts\python.exe"

if (Test-Path $VenvPy) {
    & $VenvPy $Script @Rest
    exit $LASTEXITCODE
}
if ($env:PYTHON_BIN) {
    & $env:PYTHON_BIN $Script @Rest
    exit $LASTEXITCODE
}
if (Get-Command python -ErrorAction SilentlyContinue) {
    & python $Script @Rest
    exit $LASTEXITCODE
}
if (Get-Command py -ErrorAction SilentlyContinue) {
    & py -3 $Script @Rest
    exit $LASTEXITCODE
}
Write-Error "Python 3 was not found in PATH. Run setup.ps1 or set PYTHON_BIN."
exit 1
