# Voice AI Assistant for GTA Vice City Stories 20th Anniversary Edition

A voice (and text) assistant that talks to the player through a microphone and creates scripts/scenarios in the game on its own via the local **AI Bridge** of the MoonLoader plugin (`http://127.0.0.1:38765`).

Pipeline:

```
microphone (Wine/Windows) -> /api/mic/latest.wav -> Whisper.cpp (STT) -> OpenCode agent voice-chat
  -> curl to AI Bridge (read/write/reload Lua scripts, SCM, screenshots, log)
  -> agent reply -> Piper / edge-tts / espeak-ng (TTS) -> /api/audio/play (game speaker)
```

The assistant can:
- hear and speak replies, supports barge-in and mid-task refinements ("stop" — cancel the action, "enough" — exit);
- accept text from the **Live Edit** field in the game (F1 → Live Edit → Write to AI by text...) — it enters the same loop;
- write and load Lua scripts via AI Bridge, inspect `moonloader.log` and screenshots;
- rely on a local VCS knowledge base: models, peds, weapons, map, all 1314 SCM commands, MoonLoader API (including `memory`, MinHook hooks, ImGui, input).

## Requirements

1. **MoonLoader plugin** from this repository (v1.6.1+ preferred): the built `moonloader.dll` installed in `<GTAVCS20>/plugins/`, the game running, **Start live edit** pressed in F1 → Live Edit (AI Bridge is off by default), and the microphone checkbox enabled — the plugin must serve `/api/status`.
2. **OpenCode CLI** (`opencode` in `PATH`) with a configured provider/model. By default the agent uses `opencode-go/deepseek-v4.1-flash-fast#low` — change the `model:` line in `skills/agents/voice-chat.md` to a fast model available to you if needed.
3. **Python 3** (standard library; `edge-tts` is installed for fallback TTS).
4. **STT**: `whisper.cpp` + the `ggml-base.bin` model (or specify your own via environment variables).
5. **TTS**: Piper + Russian voice `ru_RU-irina-medium` (recommended), or `edge-tts` + `ffmpeg`, or `espeak-ng`.
6. Windows 10/11 (native) or Linux/Wine (tested on Wine 11 + PipeWire/PulseAudio; microphone and speakers must work in Wine). On Windows also install **Git**, **CMake** and C++ build tools (Visual Studio Build Tools or MinGW) for building `whisper.cpp`; `ffmpeg` is optional (needed only for the `edge-tts` fallback).

## Quick start

Linux / Wine:

```bash
# 1. Build and install the plugin (from the repository root)
make install

# 2. Install the assistant's local tools (whisper.cpp, model, Piper voice, edge-tts)
bash assistant/setup.sh

# 3. Launch the game, press Start live edit in F1 → Live Edit, enable the microphone checkbox, then:
bash assistant/run.sh
```

Windows (PowerShell or the `.cmd` wrappers):

```bat
REM 1. Build/install the plugin or copy moonloader.dll into <GTAVCS20>\plugins\
REM 2. Install local tools (run once; opens PowerShell with ExecutionPolicy Bypass)
assistant\setup.cmd

REM 3. Launch the game, enable Live Edit + microphone, then:
assistant\run.cmd
```

Equivalent PowerShell commands:

```powershell
powershell -ExecutionPolicy Bypass -File assistant\setup.ps1
powershell -ExecutionPolicy Bypass -File assistant\run.ps1
```

Check discovered paths and bridge connectivity without starting the loop:

```bash
python3 assistant/voice_loop.py --check
```

On Windows use `assistant\.venv\Scripts\python.exe assistant\voice_loop.py --check` (or `assistant\run.cmd --check`).

The `setup.sh` (Linux) / `setup.ps1` (Windows) script creates:
- `assistant/tools/whisper.cpp/` — built `whisper-cli` (`whisper-cli.exe` on Windows);
- `assistant/models/ggml-base.bin` — Whisper model;
- `assistant/.venv/` — `edge-tts`/`piper-tts` (binaries in `.venv/bin` on Linux, `.venv\Scripts` on Windows);
- `assistant/models/ru_RU-irina-medium.onnx(.json)` — Piper voice;
- `assistant/config.json` — path to the game folder (gitignored).

If you install the tools manually, just specify the paths via environment variables (see below) or put the files in `assistant/tools` and `assistant/models`.

## Usage

- Speak into the microphone: "create a helicopter with a driver and put me in as a passenger", "put a marker on Diaz's mansion", "make a zombie apocalypse", "add burning buildings", etc.
- Or type in the game: **F1 → Live Edit → Write to AI by text... → Enter**.
- The assistant's speech and replies are mirrored in the game console (`[Mic]`, `[Voice AI]`, `[Text]`, `[AI]`).
- "Stop / cancel / quit" — abort the current task; the assistant keeps listening. "Enough / shut up / turn off" — terminate the process.
- The assistant writes one-off scripts to `voice_action.lua` and deletes them afterwards; persistent ones are created only on explicit request.
- While the assistant is thinking, you can refine with your voice — the refinement is sent to the agent as a `steer`.

## Environment variables

| Variable | Default | Purpose |
|---|---|---|
| `VCS_BRIDGE` | `http://127.0.0.1:38765` | Plugin AI Bridge address |
| `WHISPER_CLI` | `assistant/tools/whisper.cpp/build/bin/whisper-cli` (Windows: `...\build\bin\Release\whisper-cli.exe` or `...\build\bin\whisper-cli.exe`) | whisper.cpp binary |
| `WHISPER_MODEL` | `assistant/models/ggml-base.bin` | Whisper model |
| `PIPER_BIN` | `assistant/.venv/bin/piper` / `assistant/tools/piper/piper` (Windows: `.venv\Scripts\piper.exe` / `tools\piper\piper.exe`) | Piper binary |
| `PIPER_MODEL` | `assistant/models/ru_RU-irina-medium.onnx` | Piper voice |
| `EDGE_TTS` | `assistant/.venv/bin/edge-tts` (Windows: `.venv\Scripts\edge-tts.exe`) | Fallback TTS |
| `EDGE_VOICE` | `ru-RU-SvetlanaNeural` | edge-tts voice |
| `ESPEAK_BIN` | `espeak-ng` from `PATH` | Second fallback TTS |
| `VOICE_SESSION` | `ses_voice_chat_main` | OpenCode session ID; change it if the context is stale |
| `VOICE_AGENT_CWD` | the `assistant/` folder | OpenCode working directory (contains `skills/`) |
| `VOICE_AGENT_NAME` | `voice-chat` | Agent name from `skills/agents/voice-chat.md` |
| `VOICE_STATE_DIR` | `/tmp/vcs_voice_assistant` (Windows: `%TEMP%\vcs_voice_assistant`) | Temporary WAVs and `voice_loop.log` |
| `OPENCODE_BIN` | `opencode` | Path to the OpenCode CLI |

## How it works

- `skills/agents/voice-chat.md` — the agent's system prompt: quality rules, ready-made curl recipes for AI Bridge, a ban on dangerous experiments, personality and speaking style.
- `skills/vcs_knowledge.md` — knowledge base: MoonLoader v1.6.1 API, SCM, the bridge, peds/vehicles/weapons/map, common errors and limitations (explosions, pager, deleting vehicles/peds, input, memory/hooks).
- `skills/vcs_models.md`, `vcs_peds.md`, `vcs_weapons.md`, `vcs_map.md` — game data references generated from `default.ide`, `pedstats.dat`, `ped.dat`, `pedgrp.dat`, `weapon.dat`, `info.zon` and IPL.
- `voice_loop.py` — microphone level VAD via AI Bridge, Whisper, OpenCode, TTS, barge-in, steer, text messages from Live Edit.
- `setup.sh`, `run.sh` — tool installation and launch on Linux/Wine.
- `setup.ps1`, `run.ps1`, `setup.cmd`, `run.cmd` — native Windows installation and launch wrappers.

## Limitations and safety

- AI Bridge listens only on `127.0.0.1`; the assistant works with a local OpenCode and needs no API keys in repository files (OpenCode authorization is configured separately).
- The assistant does not use synthetic input (xdotool/ydotool/uinput) — only AI Bridge, scripts, and reading files.
- In `memory.hook` hooks the callback is synchronous and takes integer/pointer arguments; SCM commands cannot be called from it (see `vcs_knowledge.md`).
- During heavy Lua scripts, frames with a busy `luaLock` may skip a hook call (`skipped` in `memory.hookStats`).
- If the agent starts getting confused by old context, set a new `VOICE_SESSION` (e.g. `ses_voice_chat_2`) — a clean session will start.
- The default model in `skills/agents/voice-chat.md` can be replaced with any fast OpenCode model available to you.
