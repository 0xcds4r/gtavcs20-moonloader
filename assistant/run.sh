#!/usr/bin/env bash
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export VOICE_AGENT_CWD="${VOICE_AGENT_CWD:-$DIR}"
export VOICE_STATE_DIR="${VOICE_STATE_DIR:-/tmp/vcs_voice_assistant}"
exec python3 "$DIR/voice_loop.py" "$@"
