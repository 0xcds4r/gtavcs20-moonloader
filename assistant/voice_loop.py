#!/usr/bin/env python3
"""Voice/text bridge between the VCS20 MoonLoader AI Bridge and an OpenCode agent.

Pipeline: microphone (bridge WAV polling) -> Whisper.cpp STT -> OpenCode voice-chat agent
-> Piper/edge-tts/espeak-ng TTS -> bridge speaker playback, with barge-in and steering.
"""
import io
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent
BASE = os.environ.get("VCS_BRIDGE", "http://127.0.0.1:38765").rstrip("/")
STATE_DIR = Path(os.environ.get("VOICE_STATE_DIR", os.path.join(tempfile.gettempdir(), "vcs_voice_assistant")))
STATE_DIR.mkdir(parents=True, exist_ok=True)


def _which(name: str) -> str:
    return shutil.which(name) or ""


def _pick(env_name: str, candidates):
    if os.environ.get(env_name):
        return os.environ[env_name]
    for candidate in candidates:
        if candidate and Path(candidate).exists():
            return str(candidate)
    return candidates[0] if candidates else ""


WHISPER = _pick("WHISPER_CLI", [
    str(ROOT / "tools/whisper.cpp/build/bin/Release/whisper-cli.exe"),
    str(ROOT / "tools/whisper.cpp/build/bin/whisper-cli.exe"),
    str(ROOT / "tools/whisper.cpp/build/bin/Release/main.exe"),
    str(ROOT / "tools/whisper.cpp/build/bin/main.exe"),
    str(ROOT / "tools/whisper.cpp/build/bin/whisper-cli"),
    str(ROOT / "tools/whisper.cpp/build/bin/main"),
    _which("whisper-cli"),
    _which("whisper-cli.exe"),
    _which("whisper"),
])
MODEL = _pick("WHISPER_MODEL", [
    str(ROOT / "models/ggml-base.bin"),
    str(STATE_DIR / "ggml-base.bin"),
])
PIPER = _pick("PIPER_BIN", [
    str(ROOT / "tools/piper/piper.exe"),
    str(ROOT / "tools/piper/piper"),
    str(ROOT / ".venv/Scripts/piper.exe"),
    str(ROOT / ".venv/bin/piper"),
    _which("piper"),
    _which("piper.exe"),
])
PIPER_MODEL = _pick("PIPER_MODEL", [
    str(ROOT / "models/ru_RU-irina-medium.onnx"),
    str(STATE_DIR / "ru_RU-irina-medium.onnx"),
])
EDGE = _pick("EDGE_TTS", [
    str(ROOT / ".venv/Scripts/edge-tts.exe"),
    str(ROOT / ".venv/bin/edge-tts"),
    _which("edge-tts"),
    _which("edge-tts.exe"),
])
EDGE_VOICE = os.environ.get("EDGE_VOICE", "ru-RU-SvetlanaNeural")
ESPEAK = os.environ.get("ESPEAK_BIN", _which("espeak-ng") or _which("espeak-ng.exe") or _which("espeak") or _which("espeak.exe"))
SESSION = os.environ.get("VOICE_SESSION", "ses_voice_chat_main")
AGENT_CWD = os.environ.get("VOICE_AGENT_CWD", str(ROOT))
AGENT_NAME = os.environ.get("VOICE_AGENT_NAME", "voice-chat")
OPENCODE = os.environ.get("OPENCODE_BIN", _which("opencode") or "opencode")
START_LEVEL = float(os.environ.get("VOICE_START_LEVEL", "0.010"))
STOP_LEVEL = float(os.environ.get("VOICE_STOP_LEVEL", "0.006"))
SILENCE_SECONDS = float(os.environ.get("VOICE_SILENCE_SECONDS", "0.6"))
LOG = str(STATE_DIR / "voice_loop.log")
IN_WAV = str(STATE_DIR / "_in.wav")
REPLY_WAV = str(STATE_DIR / "_reply.wav")
REPLY_MP3 = str(STATE_DIR / "_reply.mp3")

speak_lock = threading.Lock()
state_lock = threading.Lock()
speaking_until = 0.0
agent_busy = False
agent_thread = None
stop_requested = False


def log(*a):
    line = time.strftime("[%H:%M:%S] ") + " ".join(str(x) for x in a)
    print(line, flush=True)
    try:
        with open(LOG, "a", encoding="utf-8") as f:
            f.write(line + "\n")
    except OSError:
        pass


def print_config():
    print("vcs voice assistant config")
    print("  agent cwd     :", AGENT_CWD)
    print("  agent name    :", AGENT_NAME)
    print("  session       :", SESSION)
    print("  bridge        :", BASE)
    print("  state dir     :", STATE_DIR)
    print("  whisper cli   :", WHISPER, "| exists:", bool(WHISPER and Path(WHISPER).exists()))
    print("  whisper model :", MODEL, "| exists:", bool(MODEL and Path(MODEL).exists()))
    print("  piper cli     :", PIPER, "| exists:", bool(PIPER and Path(PIPER).exists()))
    print("  piper model   :", PIPER_MODEL, "| exists:", bool(PIPER_MODEL and Path(PIPER_MODEL).exists()))
    print("  edge-tts      :", EDGE, "| exists:", bool(EDGE and Path(EDGE).exists()))
    print("  espeak-ng     :", ESPEAK)
    print("  opencode      :", OPENCODE)


def check_setup():
    print_config()
    try:
        with urllib.request.urlopen(BASE + "/api/status", timeout=3) as r:
            status = json.loads(r.read().decode("utf-8"))
        print("  bridge status : connected, version", status.get("version"),
              "player_available=", status.get("player_available"))
    except Exception as e:
        print("  bridge status : unavailable:", e)
    return 0


def get_json(path, timeout=5):
    with urllib.request.urlopen(BASE + path, timeout=timeout) as r:
        return json.loads(r.read().decode("utf-8"))


def get_bytes(path, timeout=8):
    with urllib.request.urlopen(BASE + path, timeout=timeout) as r:
        return r.read()


def post_bytes(path, data, timeout=10):
    req = urllib.request.Request(BASE + path, data=data, method="POST")
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.loads(r.read().decode("utf-8"))


def console_print(text, level="info"):
    try:
        post_bytes("/api/console/print?level=" + level, text.encode("utf-8"), timeout=3)
    except Exception:
        pass


def transcribe(wav_path):
    if not WHISPER or not Path(WHISPER).exists() or not MODEL or not Path(MODEL).exists():
        log("whisper not configured; set WHISPER_CLI and WHISPER_MODEL")
        return ""
    try:
        out = subprocess.run([WHISPER, "-m", MODEL, "-f", wav_path, "-l", "ru", "-nt", "-np"],
                             capture_output=True, text=True, timeout=30)
        text = out.stdout or ""
    except Exception as e:
        log("whisper error", e)
        return ""
    text = re.sub(r"\[[^\]]*\]", " ", text)
    text = " ".join(text.split()).strip()
    low = text.lower()
    hallucinations = ["редактор субтитров", "корректор", "продолжение следует", "субтитры",
                      "спасибо за просмотр", "подписывайтесь на канал",
                      "продолжение цитаты"]
    if any(h in low for h in hallucinations):
        log("ignored whisper hallucination:", text)
        return ""
    return text


def clean_for_speech(text):
    raw = text or ""
    raw = re.sub(r"```.*?```", " ", raw, flags=re.S)
    raw = re.sub(r"`([^`]*)`", r"\1", raw)
    raw = re.sub(r"\*\*([^*]*)\*\*", r"\1", raw)
    raw = re.sub(r"https?://\S+", " ", raw)
    raw = re.sub(r"\b[A-Za-z_][A-Za-z0-9_]*/[A-Za-z0-9_./?=&-]*", " ", raw)
    raw = re.sub(r"\s+", " ", raw).strip()
    sentences = re.split(r"(?<=[.!?…])\s+", raw)
    kept = []
    bad_markers = ["critical", "maximum steps", "let me", "we need", "the user", "system prompt",
                   "curl", "/api/", "handle=", "pcall", "rawthe", "bridge says", "need fix",
                   "lua error", "safepatch", "tool call", "инструмент"]
    for sent in sentences:
        item = sent.strip().strip('"\'')
        if not item:
            continue
        low = item.lower()
        if any(m in low for m in bad_markers):
            continue
        cyr = sum(1 for c in item if 'а' <= c.lower() <= 'я' or c.lower() == 'ё')
        lat = sum(1 for c in item if 'a' <= c.lower() <= 'z')
        if cyr < 2 or lat > cyr * 1.2:
            continue
        item = re.sub(r"\b(Blyat|блядь|блять)\b[,!]?\s*", "", item, flags=re.I)
        kept.append(item)
    result = " ".join(kept).strip()
    if not result:
        lowraw = raw.lower()
        if any(w in lowraw for w in ["error", "failed", "exception", "not found", "не удалось"]):
            result = "Не получилось выполнить действие, подробности в логе."
        else:
            result = "Готово."
    if len(result) > 360:
        cut = result[:360]
        idx = max(cut.rfind("."), cut.rfind("!"), cut.rfind("?"))
        if idx > 60:
            cut = cut[:idx + 1]
        result = cut
    return result


def looks_like_action(text):
    low = (text or "").lower()
    stems = ["сделай", "создай", "заспав", "спавн", "убери", "удал", "поставь", "запуст",
             "перезапуст", "измен", "открой", "закрой", "телепорт", "перемест", "дай ",
             "вылеч", "добав", "покажи", "сними", "снять", "поправ", "исправ", "напиши",
             "сохрани", "загруз", "включ", "выключ", "убер", "spawn", "delete", "create",
             "teleport", "heal", "add ", "reload", "load", "write", "fix", "change", "move",
             "follow", "езжай", "следуй", "почини", "проверь"]
    return any(s in low for s in stems)


def speak(text):
    global speaking_until
    text = clean_for_speech(text)
    if not text:
        return
    with speak_lock:
        log("AI:", text)
        console_print("[Voice AI] " + text, "success")
        ok = False
        try:
            if PIPER and Path(PIPER).exists() and PIPER_MODEL and Path(PIPER_MODEL).exists():
                r = subprocess.run([PIPER, "--model", PIPER_MODEL, "--output_file", REPLY_WAV],
                                   input=text, capture_output=True, text=True, timeout=30)
                if r.returncode != 0 or not os.path.exists(REPLY_WAV):
                    raise RuntimeError(f"piper rc={r.returncode}: {(r.stderr or '').strip()[-200:]}")
                ok = True
        except Exception as e:
            log("piper failed:", e)
        if not ok:
            try:
                if EDGE and Path(EDGE).exists() and shutil.which("ffmpeg"):
                    r = subprocess.run([EDGE, "--voice", EDGE_VOICE, "--rate=+5%", "--text", text,
                                        "--write-media", REPLY_MP3],
                                       capture_output=True, text=True, timeout=12)
                    if r.returncode != 0:
                        raise RuntimeError(f"edge-tts rc={r.returncode}")
                    subprocess.run(["ffmpeg", "-y", "-i", REPLY_MP3, "-ar", "22050", "-ac", "1",
                                    "-c:a", "pcm_s16le", REPLY_WAV],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=15, check=True)
                    ok = True
            except Exception as e:
                log("edge-tts failed:", e)
        if not ok:
            try:
                if ESPEAK and Path(ESPEAK).exists():
                    subprocess.run([ESPEAK, "-v", "ru", "-s", "150", "-p", "45", "-w", REPLY_WAV, text],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=15, check=True)
                    ok = True
            except Exception as e:
                log("espeak failed:", e)
        if not ok:
            log("no TTS available; install piper or edge-tts or espeak-ng")
            speaking_until = time.time() + 0.5
            return
        try:
            data = open(REPLY_WAV, "rb").read()
            res = post_bytes("/api/audio/play", data)
            dur = float(res.get("duration_ms", 1000)) / 1000.0
            play_seconds = min(dur, 12.0)
            speaking_until = time.time() + play_seconds + 0.9
            log(f"played {dur:.2f}s")
            start_t = time.time()
            end_t = start_t + play_seconds
            baseline = None
            consecutive = 0
            # Listen for barge-in while our own voice is playing.
            while time.time() < end_t:
                time.sleep(0.075)
                try:
                    st = get_json("/api/mic/status")
                except Exception:
                    continue
                lvl = float(st.get("level", 0.0))
                elapsed = time.time() - start_t
                if elapsed < 0.32:
                    baseline = lvl if baseline is None else baseline * 0.5 + lvl * 0.5
                    continue
                base = baseline if baseline is not None else 0.005
                threshold = max(0.022, base * 2.0 + 0.003)
                if lvl > threshold:
                    consecutive += 1
                    if consecutive >= 4:
                        try:
                            post_bytes("/api/audio/stop", b"")
                        except Exception:
                            pass
                        log(f"barge-in at {elapsed:.2f}s level={lvl:.3f} base={base:.3f}")
                        console_print("[Voice] пользователь перебил — озвучка остановлена", "warning")
                        speaking_until = time.time() + 0.12
                        return
                else:
                    consecutive = 0
                    if lvl < base * 1.4:
                        baseline = base * 0.9 + lvl * 0.1
            speaking_until = time.time() + 0.55
            time.sleep(0.5)
        except Exception as e:
            log("play error", e)
            speaking_until = time.time() + 0.3
            time.sleep(0.25)


def ask_ai(user_text):
    try:
        out = subprocess.run([OPENCODE, "run", "--session", SESSION, "--agent", AGENT_NAME,
                              "--format", "default", user_text],
                             cwd=AGENT_CWD, capture_output=True, text=True, timeout=90)
        raw = out.stdout or ""
        raw = re.sub(r"\x1b\[[0-9;]*m", "", raw)
        lines = [l.strip() for l in raw.splitlines() if l.strip()]
        answer = " ".join(lines).strip()
        if not answer:
            answer = "Я тебя услышал, но не смог сформулировать ответ."
        return answer
    except subprocess.TimeoutExpired:
        log("opencode timed out; interrupting session")
        interrupt_agent()
        return "Извини, я задумался и не успел ответить."
    except Exception as e:
        log("AI error", e)
        return "Извини, произошла ошибка."


def steer_agent(text):
    try:
        payload = json.dumps({"text": text, "delivery": "steer"}, ensure_ascii=False)
        r = subprocess.run([OPENCODE, "api", "post", f"/api/session/{SESSION}/prompt", "--data", payload],
                           cwd=AGENT_CWD, capture_output=True, text=True, timeout=10)
        if r.returncode != 0:
            log("steer failed:", (r.stderr or "").strip()[-200:])
            return False
        log("steered agent:", text)
        console_print("[Voice] уточнение передано ИИ: " + text, "warning")
        return True
    except Exception as e:
        log("steer error", e)
        return False


def interrupt_agent():
    try:
        subprocess.run([OPENCODE, "api", "post", f"/api/session/{SESSION}/interrupt"],
                       cwd=AGENT_CWD, capture_output=True, text=True, timeout=10)
    except Exception:
        pass


def agent_worker(user_text):
    global agent_busy
    try:
        answer = ask_ai(user_text)
        speak(answer)
    finally:
        with state_lock:
            agent_busy = False


def fetch_text_message():
    try:
        data = get_json("/api/assistant/next", timeout=3)
        text = data.get("text")
        if isinstance(text, str) and text.strip():
            return text.strip()
    except Exception:
        pass
    return None


def capture_speech():
    """Wait for speech and return transcribed text, or None. Respects speaking/interrupt."""
    while not stop_requested:
        try:
            st = get_json("/api/mic/status")
        except Exception:
            time.sleep(1.0)
            continue
        if not st.get("listening"):
            txt = fetch_text_message()
            if txt:
                log("text input:", txt)
                return txt, "text"
            time.sleep(0.25)
            continue
        if time.time() < speaking_until:
            time.sleep(0.1)
            continue
        txt = fetch_text_message()
        if txt:
            log("text input:", txt)
            return txt, "text"
        level = float(st.get("level", 0.0))
        if level < START_LEVEL:
            time.sleep(0.09)
            continue
        time.sleep(0.09)
        try:
            st2 = get_json("/api/mic/status")
        except Exception:
            continue
        if time.time() < speaking_until:
            continue
        if float(st2.get("level", 0.0)) < START_LEVEL:
            continue
        start_samples = int(st2.get("total_samples", 0))
        log(f"speech detected level={st2.get('level')}")
        silence_since = None
        last_total = start_samples
        while not stop_requested:
            time.sleep(0.09)
            try:
                stx = get_json("/api/mic/status")
            except Exception:
                break
            lvl = float(stx.get("level", 0.0))
            last_total = int(stx.get("total_samples", last_total))
            if lvl >= STOP_LEVEL:
                silence_since = None
            else:
                if silence_since is None:
                    silence_since = time.time()
                if time.time() - silence_since >= SILENCE_SECONDS:
                    break
            if last_total - start_samples > 16000 * 25:
                break
        duration = max(1.0, (last_total - start_samples) / 16000.0)
        seconds = max(2, min(30, int(math.ceil(duration + 2.5))))
        try:
            data = get_bytes(f"/api/mic/latest.wav?seconds={seconds}")
            with open(IN_WAV, "wb") as f:
                f.write(data)
        except Exception as e:
            log("fetch wav error", e)
            continue
        text = transcribe(IN_WAV)
        log(f"heard ({duration:.1f}s):", text)
        if not text or len(text) < 2:
            continue
        console_print("[Mic] " + text, "output")
        return text, "mic"
    return None


def main():
    global agent_busy, agent_thread, stop_requested, speaking_until
    if len(sys.argv) > 1 and sys.argv[1] in ("--check", "check"):
        return check_setup()
    open(LOG, "w").close()
    log("voice loop started (steerable)")
    if not Path(AGENT_CWD).exists():
        log("WARNING: agent cwd does not exist:", AGENT_CWD)
    while not stop_requested:
        captured = capture_speech()
        if not captured:
            continue
        text, source = captured
        low = re.sub(r"[^а-яa-zё ]+", " ", text.lower())
        low = " ".join(low.split())
        stop_all = ["хватит", "замолчи", "выключись", "отключись", "закончим", "завершай",
                    "enough", "stop listening", "выключи микрофон", "закройся"]
        stop_action = ["стоп", "прекрати", "остановись", "отмена", "отмени", "перестань", "stop"]
        if any(w in low for w in stop_all) or low in ("хватит", "всё хватит", "на этом всё"):
            stop_requested = True
            interrupt_agent()
            speak("Хорошо, замолкаю.")
            log("stop-all phrase detected; exiting")
            break
        if any(w == low or low.startswith(w + " ") or low.endswith(" " + w) or (" " + w + " ") in (" " + low + " ") for w in stop_action):
            interrupt_agent()
            with state_lock:
                agent_busy = False
            speak("Остановил.")
            log("stop-action phrase: interrupted current task, still listening")
            continue
        with state_lock:
            busy = agent_busy
        if busy:
            # Correction / addition while the agent is working: steer it immediately.
            steer_agent(text)
            speak("Понял, передал уточнение.")
            continue
        if looks_like_action(text):
            speak("Секунду, сейчас сделаю.")
        with state_lock:
            agent_busy = True
            agent_thread = threading.Thread(target=agent_worker, args=(text,), daemon=True)
            agent_thread.start()
    log("voice loop stopped")
    return 0


if __name__ == "__main__":
    sys.exit(main() or 0)
