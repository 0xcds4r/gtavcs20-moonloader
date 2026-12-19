---
title: VCS20 MoonLoader — Русский
---

[English](../en/) · **Русский**

# GTA Vice City Stories 20th Anniversary Edition — MoonLoader

MoonLoader-совместимый Lua-плагин для **GTA Vice City Stories 20th Anniversary Edition** (PC, x64). Позволяет писать скрипты на LuaJIT 2.1 с доступом к SCM-командам игры, памяти, ImGui-оверлею и встроенной консоли с редактором кода.

Плагин работает через [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader) (API v3).

## Голосовой ИИ-ассистент

В каталоге [`assistant/`](https://github.com/0xcds4r/gtavcs20-moonloader/tree/main/assistant) находится готовый голосовой/текстовый ассистент для AI Bridge (Whisper.cpp + OpenCode-агент + Piper/edge-tts): он создаёт творческие сценарии в игре голосом или текстом, проверяет логи и скриншоты, поддерживает перебивание и уточнения. Быстрый старт: `bash assistant/setup.sh && bash assistant/run.sh`, подробности — в `assistant/README.md`.

## Возможности

- **LuaJIT 2.1**: JIT, `ffi`, `jit`, `bit`, совместимость с Lua 5.2.
- **Изолированные скрипты**: у каждого скрипта свой `lua_State`, загружаются из `<game>/scripts/` рекурсивно (`*.lua`, `*.luac`).
- **Корутины**: `main()` и `lua_thread` поддерживают `wait(ms)`, `wait(0)` (один кадр), `wait(-1)` (остановить до внешнего возобновления).
- **Все 1314 SCM-команд VCS**: глобально и в таблице `scm`, включая вариативные `start_new_script`, `call`, `call_not`.
- **Игровое API**: игрок, персонажи, машины, деньги, здоровье, координаты, условия. Координаты и параметры сущностей по возможности берутся через SCM-команды, нативный доступ к памяти используется как fallback.
- **ImGui 1.92**: окна, кнопки, слайдеры, вкладки, ввод текста, `imgui.on_draw(fn)`. Рендер в `EndScene` D3D9.
- **Встроенная консоль (F1)**: лог, менеджер скриптов, Lua-редактор с подсветкой синтаксиса, автодополнением, поиском/заменой, переходами по строкам и автосохранением черновиков.
- **Конфиги и события**: `inicfg`, `addEventHandler`, метаданные скриптов.
- **Логи**: `<game>/scripts/moonloader.log`.
- **AI Bridge**: локальный HTTP API на `http://127.0.0.1:38765/` для ИИ-агентов — запись/чтение/загрузка/перезагрузка/выгрузка скриптов, выполнение консоли/Lua, чтение логов и PNG-скриншоты.
- **SAFE_PATCH защита от крашей**: нативные исключения (access violation, illegal instruction, деление на ноль), вызванные Lua-скриптами, неверным обращением к памяти, ImGui-колбэками или некорректными SCM-вызовами, перехватываются и логируются вместо краша игры. При возможности проблемный скрипт ставится на паузу.

## Установка

1. [Установите загрузчик плагинов](https://github.com/0xcds4r/gtavcs20-plugin-loader/releases/latest) в папку игры.
2. Скопируйте `moonloader.dll` в `<game>/plugins/`.
3. Положите скрипты в `<game>/scripts/` (подпапки поддерживаются).
4. Запустите игру и проверьте `<game>/scripts/moonloader.log`.

Сборка из исходников:

```sh
git clone --recursive https://github.com/0xcds4r/gtavcs20-moonloader.git
cd gtavcs20-moonloader
make -j8
make install GAME_DIR=/path/to/GTAVCS20
```

Требования: `x86_64-w64-mingw32-g++`, `x86_64-w64-mingw32-gcc`, GNU `make`.

## Первый скрипт

```lua
script_name("My Script")
script_author("Me")
script_version("1.0")
script_description("Пример скрипта для VCS MoonLoader")

function main()
    print("Hello from VCS MoonLoader! " .. jit.version)
    while true do
        wait(1000)
        if isPlayerPlaying() then
            local x, y, z = getPlayerPos()
            if x then
                print(string.format("player: %.1f %.1f %.1f", x, y, z))
            end
        end
    end
end
```

Примеры лежат в `examples/`: `hello.lua`, `game_api.lua`, `scm.lua`, `imgui.lua`, `ffi.lua`.

## Структура скрипта

### Метаданные

`script_name`, `script_author`, `script_authors`, `script_version`, `script_version_number`, `script_description`, `script_dependencies`, `script_moonloader`, `script_url`, `script_properties`.

### События

`onScriptLoad`, `onScriptTerminate`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`. Также доступен `addEventHandler(name, fn)`.

```lua
function onScriptMessage(message, script)
    print("message:", message)
end
```

В `onExitScript` и `onQuitGame` нельзя использовать `wait()` — состояние скрипта уже завершается. В `main()` и остальных событиях `wait()` разрешён.

### Потоки

```lua
local th = lua_thread.create(function(a, b)
    while true do
        wait(500)
        print("thread", a, b)
    end
end, 1, 2)
```

У потока есть методы `status()` и `terminate()`.

## Игровое API

Доступно глобально и через таблицы `game`, `player`, `char`, `car`.

### Игрок

| Функция | Описание |
| --- | --- |
| `isPlayerPlaying()` | Игрок существует и игра активна |
| `getPlayerPos()`, `getPlayerCoordinates()` | `x, y, z` или `nil`. Приоритет — SCM `get_char_coordinates` |
| `setPlayerPos(x, y, z)`, `setPlayerCoordinates(x, y, z)` | Телепорт, приоритет — SCM `set_char_coordinates` |
| `getPlayerPed()`, `getPlayerPointer()` | Нативный указатель на педа |
| `getPlayerChar()`, `getPlayerHandle()` | SCM-хендл игрока (`nil`, если не определён) |
| `getPlayerHealth()`, `setPlayerHealth(v)` | Здоровье |
| `getPlayerArmour()` | Броня |
| `getPlayerHeading()`, `setPlayerHeading(v)` | Угол поворота |
| `getPlayerCar()` | Хендл машины или `nil` (на пешем ходу `nil`) |
| `isPlayerOnFoot()` | Игрок пешком |
| `isPlayerInAnyCar()` | Игрок в машине |
| `isPlayerDead()`, `isPlayerAlive()` | Проверка состояния |
| `getPlayerMoney()`, `setPlayerMoney(v)`, `addPlayerMoney(v)` | Деньги |

### Персонажи (`char`)

`getCharPos(h)` / `setCharPos(h, x, y, z)`, `getCharCoordinates` / `setCharCoordinates`, `getCharHealth(h)` / `setCharHealth(h, v)`, `getCharArmour(h)`, `getCharHeading(h)` / `setCharHeading(h, v)`, `getCharCar(h)`, `isCharOnFoot(h)`, `isCharInAnyCar(h)`, `isCharDead(h)`, `isCharStillAlive(h)`.

### Машины (`car`)

`getCarPos(h)` / `setCarPos(h, x, y, z)`, `getCarCoordinates` / `setCarCoordinates`, `getCarHealth(h)` / `setCarHealth(h, v)`, `getCarHeading(h)` / `setCarHeading(h, v)`, `getCarModel(h)`, `getCarSpeed(h)`, `deleteCar(h)`, `markCarAsNoLongerNeeded(h)`.

### Прочее

`getGameTimer()`, `getGroundZ(x, y, z)`.

> Функции-условия возвращают `boolean`. `getPlayerChar()`/`getPlayerHandle()` возвращают SCM-хендл, который можно передавать в `getCharPos`, `isCharOnFoot` и другие SCM-команды/API персонажей.

## SCM-команды

**[Справочник с поиском по всем 1314 SCM-командам →](../scm/)**

Все 1314 команд VCS доступны двумя способами:

```lua
-- глобально
local x, y, z = get_char_coordinates(getPlayerChar())

-- через таблицу scm
local timer = scm.get_game_timer()
local health = scm.get_char_health(getPlayerChar())
```

Если имя команды конфликтует с функцией Lua/ядра (например, `print`, `wait`), используйте `scm.print`, `scm.wait`.

Условия возвращают дополнительный `boolean`:

```lua
local onFoot = is_char_on_foot(getPlayerChar())
local inCar = is_char_in_any_car(getPlayerChar())
```

### Вариативные команды

```lua
start_new_script(label, arg1, arg2, ...)
call(argsCount, outCount, localsBaseIndex, label, arg1, arg2, ...)
call_not(argsCount, outCount, localsBaseIndex, label, arg1, arg2, ...)
```

`argsCount` должен совпадать с числом оставшихся аргументов. Для принудительного типа числа используйте `scm.int(v)` и `scm.float(v)`; булевы кодируются как 0/1, строки — как SCM-строки.

`scm.script_space()` возвращает `baseAddress, size` области скриптов, пока SCM-рантайм доступен (в главном меню — `nil`).

## ImGui

```lua
local value = 0.0

imgui.on_draw(function()
    if imgui.begin_window("Demo", imgui.window_flags.always_auto_resize) then
        imgui.text("Hello from ImGui")
        value = imgui.slider_float("Value", value, 0.0, 10.0)
        if imgui.button("Click") then
            print("clicked")
        end
        imgui.end_window()
    end
end)
```

Основные функции: `imgui.on_draw(fn)`, `imgui.clear_draw()`, `imgui.is_ready()`, окна/дочерние окна, текст, кнопки, чекбоксы, слайдеры, drag, input, combo, progress bar, деревья, вкладки, группы, позиционирование и размеры окон, `imgui.get_io()`. Константы — в `imgui.window_flags` и `imgui.cond`.

Функции ImGui (кроме `on_draw`, `clear_draw`, `is_ready`) можно вызывать только внутри `on_draw`. Колбэк выполняется на render-потоке; `wait()` внутри него использовать нельзя. Также не вызывайте в `on_draw` игровое API/SCM-функции (`getPlayerPos`, `getPlayerHealth`, SCM-команды): опрашивайте их в `main()`/`lua_thread` с `wait()` и рисуйте закешированные значения.

Отрисовка идёт в `EndScene` D3D9. Если Lua-поток в этот момент занят выполнением скрипта, плагин повторно рисует последний кадр ImGui, поэтому оверлей не мигает и не пропадает.

## Встроенная консоль (F1)

Нажмите **F1** в главном меню или в игре. Пока консоль открыта, ввод мыши и клавиатуры перехватывается; DirectInput и блокировка курсора игрой отключаются, чтобы курсор свободно двигался. При закрытии ввод возвращается игре.

Вкладки:

- **Console** — цветной лог с фильтрами All/Info/Warnings/Errors, копированием, очисткой, историей команд и автодополнением по Tab.
- **Scripts** — список загруженных скриптов (ID, имя, статус, файл) с действиями Pause / Resume / Reload / Unload / Edit / Delete, список файлов в `scripts/` с фильтром, кнопками Load/Reload/Delete, New Script и Reload all.
- **Editor** — встроенный Lua-редактор: вкладки файлов, номера строк, подсветка синтаксиса, подсветка текущей/ошибочной строки, направляющие отступов, парные скобки и `end`, черновики с восстановлением, моноширинный шрифт.
  - **Сочетания клавиш**: Ctrl+S — сохранить, Ctrl+Enter — сохранить и перезагрузить скрипт, Ctrl+F — найти, Ctrl+H — заменить, Ctrl+G — перейти к строке, Ctrl+/ — закомментировать, Ctrl+Z / Ctrl+Y — отменить/повторить, Ctrl+Space — автодополнение, Ctrl+колесо — масштаб.
  - При закрытии с несохранёнными изменениями появляется подтверждение (сохранить/отменить/закрыть без сохранения).
- **Live Edit** — управление AI Bridge: запуск / остановка / перезапуск локального HTTP-сервера, копирование URL, статус, порт, число обработанных запросов и таблица последних запросов ИИ в реальном времени. Включает чекбокс **Listen microphone (live)** с захватом 16 кГц моно и индикатором уровня; аудио берётся через `GET /api/mic/latest.wav?seconds=10`, а текст передаётся через `POST /api/voice` в Lua-обработчики `onVoiceCommand(text)`.

### Команды консоли

- **Общие**: `help` (`?`), `commands [filter]`, `clear` (`cls`), `echo <text...>`, `close`, `version`, `status`, `tab <console|scripts|editor|live>`, `fps`
- **Скрипты**: `script` (`scripts`) с подкомандами `list`, `info`, `load`, `reload`, `unload`, `pause`, `resume`, `edit`, `files`, `new`, `dir`, `save`, `delete`; также `reload`, `unload`, `pause`, `resume`
- **Редактор**: `edit [file|name]`, `cat <file>`
- **Отладка**: `player`, `mem` (`memory`) с `read`/`write`/`i8`/`i16`/`i32`/`u32`/`f32`/`f64`, `scm`, `lua <code>`, `log` (`tail [n]`, `path`, `clear`)

### API консоли из Lua

```lua
console.open()
console.close()
console.is_open()
console.clear()
console.print("text")
local ok, output = console.exec("player")
```

## Другие библиотеки

- **`script`**: `script.load(file)`, `script.find(name)`, `script.list()`, `script.get(id)`, `script.this`; у скрипта есть свойства и методы `pause`, `resume`, `unload`, `reload`, `isValid`.
- **`inicfg`**: `inicfg.load([defaultTable], [file])`, `inicfg.save(table, [file])`. Файлы хранятся в `scripts/config/`.
- **`memory`**: `read(address, size)`, `write(address, value, size, [unprotect])`, `getint8/16/32/64`, `setint8/16/32/64`, `getpointer/setpointer`, `getfloat/setfloat`, `getdouble/setdouble`, `readString/writeString`, `readBytes/writeBytes`, `valid(address, [size])`, `base([module])`, `module([module])`, `scan(pattern, [start], [end], [limit])`, `find(pattern, [start], [end])`, `protect(address, size, protection)`, `alloc(size)`, `free(address)`, `call(address, ...)`.
- **Хуки (`memory.hook`)**: `memory.hook(address, function(original, a, b, c, d, e, f) ... end)` → `id`; `memory.unhook(id)`, `memory.unhookAll()`, `memory.callOriginal(id, ...)`, `memory.hookEnabled(id, bool)`, `memory.hookStats(id)` (`calls`, `skipped`, `errors`, `enabled`, `active`, `target`). Работает через MinHook (x64, до 64 хуков); до 6 целочисленных/указательных аргументов, возврат числа; `nil` — вызвать оригинал автоматически. Хуки снимаются при выгрузке скрипта.
- **Утилиты**: `print(...)`, `wait(ms)`, `thisScript()`, `reloadScripts()`, `addEventHandler(event, fn)`, `getTickCount()`, `isKeyDown(vk)`, `isKeyPressed(vk)`, `isMouseButtonDown(btn)`, `isMouseButtonPressed(btn)`, `getMousePos()`, `setMousePos(x, y)`, `setCursorVisible(bool)`, `isCursorVisible()`.
- **LuaJIT**: `require("ffi")`, `jit`, `bit` доступны сразу.

## AI Bridge (HTTP API)

Для ИИ-разработки во время работы игры MoonLoader поднимает локальный HTTP API на **`http://127.0.0.1:38765/`** (переопределяется через `MOONLOADER_AI_PORT`). Сервер слушает только loopback и не имеет аутентификации — не открывайте его во внешнюю сеть.

```sh
curl http://127.0.0.1:38765/api/status
curl -X PUT --data-binary @my_script.lua 'http://127.0.0.1:38765/api/scripts/write?path=my_script.lua&reload=1'
curl -X POST 'http://127.0.0.1:38765/api/scripts/load?path=my_script.lua'
curl -X POST --data-binary 'player' http://127.0.0.1:38765/api/console/exec
curl -X POST --data-binary '=1+2' http://127.0.0.1:38765/api/lua
curl 'http://127.0.0.1:38765/api/log?lines=200'
curl http://127.0.0.1:38765/api/screenshot -o screenshot.png
```

Эндпоинты:

- `GET /api/status` — версия, порт, пути, доступность SCM/игрока, позиция игрока, состояние консоли, загруженные скрипты.
- `GET /api/scripts` — загруженные скрипты и файлы в `scripts/`.
- `GET /api/scripts/read?path=file.lua`
- `PUT /api/scripts/write?path=file.lua[&reload=1]` — исходник в теле запроса.
- `POST /api/scripts/delete?path=file.lua`
- `POST /api/scripts/load?path=file.lua`
- `POST /api/scripts/reload?path=file.lua` (без `path` — все скрипты)
- `POST /api/scripts/unload?query=name|id|file.lua`, `POST /api/scripts/pause?query=...`, `POST /api/scripts/resume?query=...`
- `POST /api/console/exec` — команда консоли (тело или `?cmd=`), возвращает `{"ok":...,"output":...}`.
- `POST /api/lua` — выполнить Lua в постоянном консольном состоянии (стандартный Lua/библиотеки, без игровых глобалов скриптов; тело или `?code=`), возвращает перехваченный вывод.
- `GET /api/log?lines=200` или `?bytes=65536` — хвост `moonloader.log`.
- `GET /api/scm/search?q=driveby&limit=60` — поиск по всем 1314 SCM-командам с точными сигнатурами.
- `GET /api/screenshot` — текущий кадр в PNG (игра + ImGui-оверлей).
- `POST /api/console/open`, `POST /api/console/close`.
- `POST /api/console/print` — добавить текст в лог консоли.
- `POST /api/assistant/text` — отправить текст ИИ (поле ввода в Live Edit); `GET /api/assistant/next` — получить следующее сообщение.
- `GET /api/mic/status` — состояние микрофона, уровень, длительность и устройство.
- `POST /api/mic/start`, `POST /api/mic/stop`, `POST /api/mic/enable?on=1|0` — управление захватом микрофона.
- `GET /api/mic/latest.wav?seconds=10` — последние N секунд (до 30) в WAV 16 кГц моно 16-bit PCM.
- `POST /api/voice` — текст транскрипта; сохраняется как последний голосовой текст и отправляется в Lua-событие `onVoiceCommand(text)`.
- `POST /api/audio/play` — сырое WAV-аудио в теле; асинхронно проигрывается через динамики.
- `POST /api/audio/stop`, `GET /api/audio/status` — остановка/статус воспроизведения.

Микрофон + динамик образуют полный голосовой цикл для подключённого ИИ: WAV с микрофона → STT → ответ LLM → TTS WAV → `POST /api/audio/play`.

## Частые вопросы

**В меню `getPlayerPos()` возвращает `nil`.**
Это нормально: в главном меню пед игрока ещё не создан и SCM-рантайм может быть недоступен. Проверяйте `isPlayerPlaying()` или загружайте сохранение.

**`scm.script_space()` возвращает `nil`.**
SCM-рантайм инициализируется только в игровом режиме после загрузки сохранения.

**Скрипт не загрузился.**
Проверьте `<game>/scripts/moonloader.log`: ошибки синтаксиса и выполнения пишутся туда. Для проверки синтаксиса можно открыть файл в редакторе (F1 → Editor → Save & Reload).

**Куда пишутся конфиги и черновики?**
Конфиги — в `scripts/config/`, черновики редактора — в `scripts/config/drafts/`.

## Архитектура

```
src/
  common.h                     сигнатуры, оффсеты и vtable-слоты бинарника игры
  main.cpp                     экспорт DLL (VCSPLUGIN_Init)
  MoonLoaderPlugin.{hpp,cpp}   композиция и жизненный цикл плагина
  core/                        Logger, GamePaths, FileSystem
  game/                        D3D9FrameHook, GameMemory
  lua/                         ScriptEngine, LuaScript, LuaState, LuaThread, LuaBinder, GameApi
  scm/                         ScmBridge, ScmCommands.inc
  ui/                          ImGuiLayer, ImGuiBinder
  console/                     Console, ConsoleCommands, CodeEditor
tools/
  generate_scm_commands.py     генерация списка SCM-команд из метаданных Sanny
```

- Все зависящие от бинарника игры сигнатуры, оффсеты инструкций, структур и vtable-слоты вынесены в `src/common.h`; при обновлении исполняемого файла игры правится только этот файл.
- Lua-скрипты выполняются на отдельном worker-потоке.
- SCM-вызовы ставятся в очередь и выполняются на игровом script-потоке; вызывающий код ждёт результат.
- ImGui рисуется на render-потоке в `EndScene` под отдельной синхронизацией; при занятом Lua-локе перерисовывается последний кадр.

## Сторонние компоненты

- **LuaJIT 2.1** — MIT, `third_party/luajit`.
- **Dear ImGui 1.92** — MIT, `third_party/imgui`.
- Заголовки загрузчика — `include/` (submodule `gtavcs20-plugin-loader`, ветка `include`).
