#!/usr/bin/env bash
# Installs local voice tools into assistant/{tools,models,.venv} and writes config.json.
# Requires: git, cmake, C++ compiler, python3 with venv, curl.
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$DIR"
mkdir -p tools models
STATE_DIR="${VOICE_STATE_DIR:-/tmp/vcs_voice_assistant}"
TMP="$HOME/.cache/vcs-voice-assistant"
mkdir -p "$TMP"

echo "[1/5] Python venv + edge-tts (fallback TTS)"
if [ ! -x "$DIR/.venv/bin/python" ]; then
  python3 -m venv "$DIR/.venv"
fi
"$DIR/.venv/bin/pip" install --quiet --upgrade pip wheel
"$DIR/.venv/bin/pip" install --quiet edge-tts || echo "  edge-tts install failed (optional fallback)"

echo "[2/5] whisper.cpp (STT)"
if [ ! -x "$DIR/tools/whisper.cpp/build/bin/whisper-cli" ]; then
  if [ ! -d "$DIR/tools/whisper.cpp/.git" ]; then
    git clone --depth 1 https://github.com/ggerganov/whisper.cpp "$DIR/tools/whisper.cpp"
  fi
  cmake -S "$DIR/tools/whisper.cpp" -B "$DIR/tools/whisper.cpp/build" \
    -DCMAKE_BUILD_TYPE=Release -DWHISPER_BUILD_TESTS=OFF -DWHISPER_BUILD_SERVER=OFF
  cmake --build "$DIR/tools/whisper.cpp/build" --config Release -j "$(nproc 2>/dev/null || echo 4)"
fi

echo "[3/5] Whisper model (ggml-base.bin, ~148 MB)"
if [ ! -f "$DIR/models/ggml-base.bin" ]; then
  curl -L --fail --retry 3 -o "$DIR/models/ggml-base.bin.tmp" \
    "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.bin"
  mv "$DIR/models/ggml-base.bin.tmp" "$DIR/models/ggml-base.bin"
fi

echo "[4/5] Piper Russian voice (ru_RU-irina-medium)"
if [ ! -x "$DIR/.venv/bin/piper" ]; then
  "$DIR/.venv/bin/pip" install --quiet piper-tts || echo "  piper-tts install failed; edge-tts/espeak fallback will be used"
fi
if [ ! -f "$DIR/models/ru_RU-irina-medium.onnx" ]; then
  for ext in onnx onnx.json; do
    curl -L --fail --retry 3 -o "$DIR/models/ru_RU-irina-medium.$ext.tmp" \
      "https://huggingface.co/rhasspy/piper-voices/resolve/main/ru/ru_RU/irina/medium/ru_RU-irina-medium.$ext"
    mv "$DIR/models/ru_RU-irina-medium.$ext.tmp" "$DIR/models/ru_RU-irina-medium.$ext"
  done
fi

echo "[5/5] config.json + check"
if [ ! -f "$DIR/config.json" ]; then
  GAME_DIR="${GAME_DIR:-$HOME/.wine/drive_c/Games/GTAVCS20}"
  if [ ! -d "$GAME_DIR/Data" ]; then
    read -r -p "Path to GTAVCS20 folder (contains Data/): " GAME_DIR
  fi
  python3 - "$GAME_DIR" "$DIR/config.json" <<'PY'
import json, sys, os
game = sys.argv[1]
out = sys.argv[2]
data = os.path.join(game, "Data")
json.dump({"bridge_url": "http://127.0.0.1:38765", "game_dir": game, "data_dir": data},
          open(out, "w", encoding="utf-8"), ensure_ascii=False, indent=2)
print("wrote", out, "->", game)
PY
fi

VOICE_AGENT_CWD="$DIR" python3 "$DIR/voice_loop.py" --check
echo
echo "Done. Start the game, enable the mic checkbox in MoonLoader, then run:"
echo "  bash \"$DIR/run.sh\""
