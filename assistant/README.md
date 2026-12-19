# Голосовой ИИ-ассистент для GTA Vice City Stories 20th Anniversary Edition

Голосовой (и текстовый) ассистент, который общается с игроком через микрофон и сам создаёт скрипты/сценарии в игре через локальный **AI Bridge** плагина MoonLoader (`http://127.0.0.1:38765`).

Цепочка:

```
микрофон (Wine) -> /api/mic/latest.wav -> Whisper.cpp (STT) -> OpenCode-агент voice-chat
  -> curl к AI Bridge (чтение/запись/перезагрузка Lua-скриптов, SCM, скриншоты, лог)
  -> ответ агента -> Piper / edge-tts / espeak-ng (TTS) -> /api/audio/play (динамик игры)
```

Ассистент умеет:
- слышать и озвучивать ответы, поддерживает перебивание (barge-in) и уточнения по ходу работы («стоп» — прервать действие, «хватит» — выйти);
- принимать текст из поля **Live Edit** в игре (F1 → Live Edit → Write to AI by text...) — он попадает в тот же цикл;
- писать и загружать Lua-скрипты через AI Bridge, проверять лог `moonloader.log` и скриншоты;
- опираться на локальную базу знаний VCS: модели, педы, оружие, карта, все 1314 SCM-команд, API MoonLoader (включая `memory`, хуки через MinHook, ImGui, ввод).

## Что нужно

1. **Плагин MoonLoader** из этого репозитория (желательно v1.6.1+): собранный `moonloader.dll` установлен в `<GTAVCS20>/plugins/`, игра запущена, в F1 → Live Edit нажата **Start live edit** (AI Bridge по умолчанию выключен) и включена галочка микрофона — плагин должен отдавать `/api/status`.
2. **OpenCode CLI** (`opencode` в `PATH`) с настроенным провайдером/моделью. По умолчанию агент использует `opencode-go/deepseek-v4.1-flash-fast#low` — при необходимости поменяйте строку `model:` в `.opencode/agents/voice-chat.md` на доступную вам быструю модель.
3. **Python 3** (стандартная библиотека; для fallback-озвучки ставится `edge-tts`).
4. **STT**: `whisper.cpp` + модель `ggml-base.bin` (или укажите свои через переменные окружения).
5. **TTS**: Piper + русский голос `ru_RU-irina-medium` (рекомендуется), либо `edge-tts` + `ffmpeg`, либо `espeak-ng`.
6. Linux/Wine (проверено на Wine 11 + PipeWire/PulseAudio; микрофон и динамики должны работать в Wine).

## Быстрый старт

```bash
# 1. Соберите и установите плагин (из корня репозитория)
make install

# 2. Установите локальные инструменты ассистента (whisper.cpp, модель, Piper-голос, edge-tts)
bash assistant/setup.sh

# 3. Запустите игру, в F1 → Live Edit нажмите Start live edit, включите галочку микрофона, затем:
bash assistant/run.sh
```

Проверить найденные пути и связь с мостом без запуска цикла:

```bash
python3 assistant/voice_loop.py --check
```

Скрипт `setup.sh` создаёт:
- `assistant/tools/whisper.cpp/` — собранный `whisper-cli`;
- `assistant/models/ggml-base.bin` — модель Whisper;
- `assistant/.venv/` — `edge-tts`/`piper-tts`;
- `assistant/models/ru_RU-irina-medium.onnx(.json)` — голос Piper;
- `assistant/config.json` — путь к папке игры (игнорируется git).

Если ставите инструменты вручную, просто укажите пути через переменные окружения (см. ниже) или положите файлы в `assistant/tools` и `assistant/models`.

## Использование

- Говорите в микрофон: «создай вертолёт с водителем и посади меня пассажиром», «поставь метку на особняк Диаса», «сделай зомби-апокалипсис», «добавь горящие здания» и т.п.
- Или пишите текстом в игре: **F1 → Live Edit → Write to AI by text... → Enter**.
- Речь и ответы ассистента дублируются в игровую консоль (`[Mic]`, `[Voice AI]`, `[Text]`, `[AI]`).
- «Стоп / отмена / прекрати» — прервать текущую задачу, ассистент продолжает слушать; «хватит / замолчи / выключись» — завершить процесс.
- Ассистент пишет одноразовые скрипты в `voice_action.lua` и удаляет их после; постоянные — по явной просьбе.
- Пока ассистент думает, можно уточнять голосом — уточнение отправляется агенту как `steer`.

## Переменные окружения

| Переменная | По умолчанию | Назначение |
|---|---|---|
| `VCS_BRIDGE` | `http://127.0.0.1:38765` | Адрес AI Bridge плагина |
| `WHISPER_CLI` | `assistant/tools/whisper.cpp/build/bin/whisper-cli` | Бинарь whisper.cpp |
| `WHISPER_MODEL` | `assistant/models/ggml-base.bin` | Модель Whisper |
| `PIPER_BIN` | `assistant/.venv/bin/piper` / `assistant/tools/piper/piper` | Бинарь Piper |
| `PIPER_MODEL` | `assistant/models/ru_RU-irina-medium.onnx` | Голос Piper |
| `EDGE_TTS` | `assistant/.venv/bin/edge-tts` | Fallback TTS |
| `EDGE_VOICE` | `ru-RU-SvetlanaNeural` | Голос edge-tts |
| `ESPEAK_BIN` | `espeak-ng` из `PATH` | Второй fallback TTS |
| `VOICE_SESSION` | `ses_voice_chat_main` | ID сессии OpenCode; смените, если контекст устарел |
| `VOICE_AGENT_CWD` | папка `assistant/` | Рабочая папка OpenCode (здесь лежит `.opencode/`) |
| `VOICE_AGENT_NAME` | `voice-chat` | Имя агента из `.opencode/agents/voice-chat.md` |
| `VOICE_STATE_DIR` | `/tmp/vcs_voice_assistant` | Временные WAV и `voice_loop.log` |
| `OPENCODE_BIN` | `opencode` | Путь к CLI OpenCode |

## Как это устроено

- `.opencode/agents/voice-chat.md` — системный промпт агента: правила качества, готовые рецепты curl к AI Bridge, запрет на опасные эксперименты, характер и стиль речи.
- `.opencode/vcs_knowledge.md` — база знаний: API MoonLoader v1.6.1, SCM, мост, педы/машины/оружие/карта, типичные ошибки и ограничения (взрывы, педжер, удаление машин/педов, input, memory/хуки).
- `.opencode/vcs_models.md`, `vcs_peds.md`, `vcs_weapons.md`, `vcs_map.md` — справочники данных игры, сгенерированные из `default.ide`, `pedstats.dat`, `ped.dat`, `pedgrp.dat`, `weapon.dat`, `info.zon` и IPL.
- `voice_loop.py` — VAD по уровню микрофона через AI Bridge, Whisper, OpenCode, TTS, barge-in, steer, текстовые сообщения из Live Edit.
- `setup.sh`, `run.sh` — установка инструментов и запуск.

## Ограничения и безопасность

- AI Bridge слушает только `127.0.0.1`; ассистент работает с локальным OpenCode и не требует API-ключей в файлах репозитория (авторизация OpenCode настраивается отдельно).
- Ассистент не использует синтетический ввод (xdotool/ydotool/uinput) — только AI Bridge, скрипты и чтение файлов.
- В хуках `memory.hook` коллбэк синхронный и с целочисленными/указательными аргументами; SCM-команды из него вызывать нельзя (см. `vcs_knowledge.md`).
- Во время тяжёлых Lua-скриптов кадры с занятой `luaLock` могут пропускать вызов хука (`skipped` в `memory.hookStats`).
- Если агент начал путаться в старом контексте, задайте новый `VOICE_SESSION` (например, `ses_voice_chat_2`) — начнётся чистая сессия.
- Модель по умолчанию в `.opencode/agents/voice-chat.md` можно заменить на любую быструю доступную модель OpenCode.
