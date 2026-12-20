# GTA Vice City Stories 20th Anniversary Edition — MoonLoader

[English](README.en.md) · **Русский**

C++ MoonLoader-совместимый Lua-плагин для **GTA Vice City Stories 20th Anniversary Edition** (PC, x64), построенный на [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader) API v3.

Lua-скрипты автоматически загружаются из `<game>/scripts/` (включая подпапки) и могут использовать корутины с `wait()`, метаданные, события, конфиги, работу с памятью и игроком, все SCM-команды VCS, LuaJIT FFI и ImGui-оверлей.

Каталог `include/` — git submodule, указывающий на ветку `include` репозитория [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader), в которой лежат только заголовки загрузчика (при клонировании инициализируйте submodules). Репозиторий загрузчика автоматически синхронизирует эту ветку из `main/include/`, а workflow `Update include submodule` здесь обновляет закреплённый коммит submodule каждый час и при каждом пуше в `main`.

## Голосовой ИИ-ассистент

В каталоге [`assistant/`](assistant/README.md) лежит готовый голосовой/текстовый ИИ-ассистент: Whisper.cpp (STT) + OpenCode-агент + Piper/edge-tts (TTS), который через локальный AI Bridge создаёт сценарии в игре, проверяет логи/скриншоты и поддерживает перебивание и уточнения голосом. Установка и запуск: `bash assistant/setup.sh && bash assistant/run.sh` (подробности — в [`assistant/README.md`](assistant/README.md)).

## Документация

- Полная документация на GitHub Pages: [English](https://0xcds4r.github.io/gtavcs20-moonloader/en/) · [Русский](https://0xcds4r.github.io/gtavcs20-moonloader/ru/)
- Исходники Markdown: [`docs/en/index.md`](docs/en/index.md) · [`docs/ru/index.md`](docs/ru/index.md)
- [`README.en.md`](README.en.md) — английская версия этого README

## Возможности

- Нативный x64 C++17 плагин (`moonloader.dll`, экспорт `VCSPLUGIN_Init`, loader API v3).
- Встроенный **LuaJIT 2.1** (`third_party/luajit`), отдельный `lua_State` на каждый скрипт. Включены JIT, FFI (`ffi`), `jit`, `bit` и совместимость с Lua 5.2 (`goto`, `__len` и т.д.).
- Рекурсивная загрузка скриптов из `<game>/scripts/`: `*.lua` и `*.luac` в любых подпапках.
- Корутинный `main()` с `wait(ms)`, `wait(0)` (один кадр), `wait(-1)` (приостановить).
- Дополнительные потоки через `lua_thread.create(fn, ...)`; события также выполняются как корутины и могут вызывать `wait()`.
- MoonLoader-метаданные: `script_name`, `script_author`, `script_authors`, `script_version`, `script_version_number`, `script_description`, `script_dependencies`, `script_moonloader`, `script_url`, `script_properties`.
- События: `onScriptLoad`, `onScriptTerminate`, `onScriptReload`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onWindowMessage(msg, wparam, lparam)`, игровые `onLoadGame()`, `onStartNewGame()`, `onSaveGame(slot)`, геймплейные `onPlayerWasted`, `onPlayerRespawn`, `onWeaponFired`, `onMissionPassed`, `onPedKilled`, `onVehicleDestroyed`, `onVoiceCommand`, а также `addEventHandler(name, fn)` и `removeEventHandler(name, fn)` (возвращает число удалённых обработчиков). `require()` ищет модули в `<game>/scripts/`.
- Управление скриптами: `script.load`, `script.find`, `script.list`, `script.get`, `script.this`; у объекта скрипта есть свойства и методы `pause` / `resume` / `unload` / `reload` / `isValid`.
- INI-конфиги `inicfg.load` / `inicfg.save` в `<game>/scripts/config/`.
- `memory.read` / `memory.write`, `getint8/16/32`, `setint8/16/32`, `getint64/setint64`, `getpointer/setpointer`, `getfloat/setfloat`, `getdouble/setdouble`, `readString/writeString`, `readBytes/writeBytes`, `valid`.
- `memory.base([module])` / `memory.module([module])` — база и размер модуля; `memory.scan(pattern, [start], [end], [limit])` / `memory.find(pattern, [start], [end])` — поиск сигнатур с `??`; `memory.protect(addr, size, prot)`, `memory.alloc(size)`, `memory.free(addr)`.
- `memory.call(address, ...)` — безопасный вызов функции с целочисленными/указательными аргументами (до 6, x64 integer ABI).
- `memory.hook(address, fn)` — хук функции через MinHook (до 64 хуков, автоматическое снятие при выгрузке скрипта), `memory.unhook(id)`, `memory.unhookAll()`, `memory.callOriginal(id, ...)`, `memory.hookEnabled(id, bool)`, `memory.hookStats(id)`. Коллбэк `function(original, a, b, c, d, e, f)` получает до 6 целочисленных/указательных аргументов; верните число, чтобы подменить результат, либо `nil` — тогда оригинал вызывается автоматически. `original(...)` вызывает оригинальную функцию. Коллбэк выполняется синхронно в потоке, вызвавшем функцию; не вызывайте из него SCM-команды (только memory/FFI/print). Если Lua-поток занят, хук пропускает коллбэк и вызывает оригинал (счётчик `skipped` в `hookStats`).
- Ввод и курсор: `isKeyDown/isKeyUp`, `isKeyPressed/isKeyReleased`, `isMouseButtonDown/isMouseButtonPressed/isMouseButtonReleased`, `getMousePos()`, `setMousePos(x, y)`, `setCursorVisible(bool)`, `isCursorVisible()` и таблица `input` (`keyState`/`mouseButtonState`); снимок ввода обновляется раз за тик и общий для всех скриптов.
- `getTickCount()`.
- MoonLoader-style игровое API: таблицы `game`, `player`, `char`, `car` и глобальные алиасы:
  - Игрок: `isPlayerPlaying` (учитывает реальную загрузку игры), `getPlayerPos`/`setPlayerPos`, `getPlayerCoordinates`/`setPlayerCoordinates`, `getPlayerPed`/`getPlayerPointer`, `getPlayerChar`/`getPlayerHandle`, `getPlayerHealth`/`setPlayerHealth`, `getPlayerArmour`, `getPlayerHeading`/`setPlayerHeading`, `getPlayerCar`, `isPlayerOnFoot`, `isPlayerInAnyCar`, `isPlayerDead`, `isPlayerAlive`, `getPlayerMoney`/`setPlayerMoney`/`addPlayerMoney`, `player.getWantedLevel/setWantedLevel/clearWantedLevel` (и глобальные `getPlayerWantedLevel/setPlayerWantedLevel/clearPlayerWantedLevel`), `player.giveWeapon/removeWeapons/setCurrentWeapon`, глобальные `getPlayerCurrentWeapon/getPlayerAmmoInWeapon/hasPlayerWeapon` и `getCharCurrentWeapon/getCharAmmoInWeapon/hasCharWeapon`, `player.increaseMaxHealth/increaseMaxArmour`, `player.setFrozen/setFastReload/setInfiniteSprint/setControlEnabled/addArmour`
  - Персонажи: `getCharPos`/`setCharPos`, `getCharCoordinates`/`setCharCoordinates`, `getCharHealth`/`setCharHealth`, `getCharArmour`, `getCharHeading`/`setCharHeading`, `getCharCar`, `isCharOnFoot`, `isCharInAnyCar`, `isCharDead`, `isCharStillAlive`, `getCharPointer(h)` (нативный `CPed*`)
  - Машины: `getCarPos`/`setCarPos`, `getCarCoordinates`/`setCarCoordinates`, `getCarHealth`/`setCarHealth`, `getCarHeading`/`setCarHeading`, `getCarModel`, `getCarSpeed`, `car.getMaxHealth/setMaxHealth`, `deleteCar`, `markCarAsNoLongerNeeded`
  - Прочее: `getGameTimer`, `getGroundZ`, `game.getState`, `game.state`, `game.isGameLoaded`/`isLoaded`, `game.isMenuActive`, `game.skipIntro`, `game.loadSave/cancelLoadSave/getLoadStatus/saveGame/cancelSaveGame/getSaveStatus`, `game.getTimeOfDay`, `game.isModelLoaded`, `game.playSoundAt`, `game.getZoneName`, `game.offsets` (смещения полей VCS: `positionX/Y/Z`, `pedInVehicleFlag`, `pedVehiclePointer`, `poolEntityStride`)
  - Координаты игрока и хендлы берутся через SCM-команды `get_char_coordinates`/`set_char_coordinates` (и `get_car_coordinates` для машин) через `ScmBridge::Invoke`; нативный доступ к памяти — только fallback, если SCM-рантайм недоступен. `getPlayerChar()` возвращает SCM-хендл игрока, найденный по педу. `getPlayerCar()`/`getCharCar()` возвращают `nil`, если игрок пешком. Условия SCM возвращают в Lua `boolean`.
- Все 1314 SCM-команды VCS доступны как Lua-функции (`create_object`, `create_car`, `get_car_coordinates`, `set_car_heading`, `delete_car`, `start_new_script`, `call`, `call_not`, ...), сгенерированные из `include/vcsscripting.h`; для introspection есть `scm.count`, `scm.find`, `scm.describe`, `scm.invoke`, `scm.invokeSafe`, `scm.safe.*`. Команды с именами, конфликтующими с Lua/ядром, доступны в таблице `scm` (`scm.print`, `scm.wait`). Вариативные команды поддерживаются, см. раздел ниже.
- **ImGui 1.92** (`imgui`): рендер в D3D9 `EndScene`, обработка `Reset`, ввод Win32 с перехватом, окна, текст, кнопки, чекбоксы, слайдеры, поля ввода, combo, вкладки, дочерние окна, деревья и `imgui.on_draw(fn)`. Если Lua-поток занят в кадре, плагин перерисовывает последний кадр ImGui, поэтому окна не мигают.
- **Встроенная консоль MoonLoader** (**F1**) в игре и главном меню: тёмно-фиолетовый стеклянный UI с розово-янтарно-бирюзовым акцентом, сайдбар (Console / Scripts / Editor), цветной лог с фильтрами All/Info/Warnings/Errors, история команд, автодополнение по Tab, карточки скриптов, отладочные команды памяти/игрока/Lua и встроенный Lua-редактор с номерами строк, подсветкой синтаксиса, автодополнением, поиском/заменой, переходом к строке, диагностикой и Save / Save & Reload. Доступна из Lua как таблица `console` (`console.exec`, `console.open`, `console.close`, `console.is_open`, `console.clear`, `console.print`).
- Lua-скрипты выполняются в отдельном worker-потоке; SCM-обёртки ждут выполнения на игровом script-потоке и возвращают выходные параметры в Lua. SCM-вызовы используют ротацию слотов и передают входные операнды как immediates, избегая коллизий слотов и проблем с локальными переменными. ImGui-колбэки выполняются на render-потоке под локом, при занятом локе оверлей не пропадает.
- Тиканье кадров и оверлей через минимальный хук `Direct3DCreate9` / `IDirect3DDevice9::EndScene` / `Reset`.
- Лог в `<game>/scripts/moonloader.log`.
- **AI Bridge (по умолчанию выключен; включается в F1 → Live Edit → Start live edit или `MOONLOADER_AI_AUTOSTART=1`)**: локальный HTTP API на `http://127.0.0.1:38765/` для ИИ-агентов: список/чтение/запись скриптов, загрузка/перезагрузка/выгрузка/пауза/возобновление, выполнение команд консоли и Lua, чтение лога и скриншот текущего кадра в PNG. Слушает только loopback.
- **SAFE_PATCH защита от крашей**: нативные исключения в Lua-потоках (включая неверное использование FFI), memory-хелперах, ImGui-колбэках, консольном Lua и SCM-обработчиках игрового потока перехватываются через vectored exception handler и логируются вместо краша игры; проблемный скрипт ставится на паузу.

## Архитектура (C++17, ООП)

Плагин разделён на небольшие классы с одной ответственностью:

```
src/
  common.h                     сигнатуры, оффсеты и vtable-слоты бинарника игры
  main.cpp                     экспорт DLL (VCSPLUGIN_Init)
  MoonLoaderPlugin.{hpp,cpp}   композиция и жизненный цикл плагина
  core/
    Logger.{hpp,cpp}           потокобезопасный файловый логгер с временем
    GamePaths.{hpp,cpp}        поиск game/, plugins/, scripts/, scripts/config/
    FileSystem.{hpp,cpp}       рекурсивный обход файлов, чтение/запись, пути
    SafePatch.{hpp,cpp}        vectored exception handler / защита от нативных крашей
    NativeHook.{hpp,cpp}       хуки функций через MinHook (Lua API memory.hook)
  game/
    IFrameHook.hpp             абстрактный интерфейс источника кадров
    D3D9FrameHook.{hpp,cpp}    хуки D3D9 CreateDevice/EndScene/Reset
    GameMemory.{hpp,cpp}       пед игрока, координаты и SCM-хендл игрока
  lua/
    IScript.hpp                абстрактный интерфейс скрипта + ScriptMetadata
    ScriptEngine.{hpp,cpp}     скрипты, загрузка/перезагрузка, события, тики, render-лок
    LuaState.{hpp,cpp}         RAII-обёртка lua_State, load/pcall/traceback
    LuaThread.{hpp,cpp}        корутина с планированием wait
    LuaScript.{hpp,cpp}        реализация IScript: состояние, потоки, метаданные, события, ImGui
    LuaBinder.{hpp,cpp}        строит Lua API (глобалы, библиотеки, метатаблицы, userdata)
    GameApi.{hpp,cpp}          MoonLoader-style API player/char/car поверх SCM и GameMemory
  scm/
    ScmBridge.{hpp,cpp}        очередь SCM-команд в общий script runtime и результаты
    ScmCommands.inc            сгенерированные дескрипторы всех 1314 SCM-команд VCS
  ui/
    ImGuiLayer.{hpp,cpp}       контекст ImGui, D3D9 backend, WndProc, кадр/повтор кадра
    ImGuiBinder.{hpp,cpp}      Lua API `imgui`
  console/
    Console.{hpp,cpp}          состояние консоли, команды, вкладки, редактор, F1
    ConsoleCommands.{hpp,cpp}  встроенные отладочные/скриптовые/редакторные команды
    CodeEditor.{hpp,cpp}       кастомный Lua-редактор с подсветкой/диагностикой
tools/
  generate_scm_commands.py     перегенерация src/scm/ScmCommands.inc из метаданных Sanny
```

Принципы:

- **Инкапсуляция:** каждый класс скрывает свои ресурсы (`LuaState` владеет `lua_State*`, `LuaScript` — корутинами и ссылками событий/ImGui, `Logger` — локом, `ImGuiLayer` — D3D9/WndProc).
- **Абстракция / полиморфизм:** `IScript` реализует `LuaScript`; `IFrameHook` реализует `D3D9FrameHook`; `ScriptEngine` зависит только от интерфейсов.
- **Композиция:** `MoonLoaderPlugin` собирает `GamePaths`, `Logger`, `GameMemory`, `ImGuiLayer`, `D3D9FrameHook` и `ScriptEngine`.
- **RAII:** Lua-состояния, скрипты, потоки и локи очищаются автоматически; `ScriptEngine::ExecutionContextGuard` восстанавливает контекст скрипта/потока.
- **Единая ответственность:** пути, логирование, Lua API, корутины, события, SCM-мост, ImGui и хуки кадров разделены по классам.
- **Единый источник данных о бинарнике:** все сигнатуры, оффсеты инструкций, структур и vtable-слоты игры лежат в `src/common.h`; при обновлении бинарника игры правится только он.

## Сборка

Требования: `x86_64-w64-mingw32-g++`, `x86_64-w64-mingw32-gcc`, host `gcc`, GNU `make`.

```sh
git clone --recursive https://github.com/0xcds4r/gtavcs20-moonloader.git
cd gtavcs20-moonloader
# или в существующем клоне:
git submodule update --init --recursive

make -j8
make install GAME_DIR=/path/to/GTAVCS20
```

В Windows соберите `moonloader.dll` (или распакуйте релизный ZIP) и запустите `install.cmd` (или `powershell -ExecutionPolicy Bypass -File install.ps1`): скрипт копирует DLL в `<GTAVCS20>\plugins\`, создаёт `scripts\`, кладёт `example.lua`, если его ещё нет, и копирует аудио-DLL загрузчика при наличии. `tests\windows_smoke.cmd` запускает Lua smoke-тест в игре на нативной Windows.

Makefile собирает статическую LuaJIT из `third_party/luajit` с `LUAJIT_ENABLE_FFI=1` и `LUAJIT_ENABLE_LUA52COMPAT`, компилирует ImGui из `third_party/imgui` и MinHook из `third_party/minhook`, затем линкует всё в `moonloader.dll`. `make install` копирует `moonloader.dll` в `<game>/plugins/` и создаёт `<game>/scripts/`.

GitHub Actions:

- `build.yml` — сборка `moonloader.dll` на push/PR и публикация релизов с `plugins/moonloader.dll` и `scripts/*.lua` по тегам `v*`.
- `update-include.yml` — ежечасное обновление submodule `include` до последней ветки `include` загрузчика.
- В `gtavcs20-plugin-loader` workflow `sync-include.yml` синхронизирует `main/include/` в ветку `include`.

## Установка

1. [Установите загрузчик плагинов](https://github.com/0xcds4r/gtavcs20-plugin-loader/releases/latest) в папку игры.
2. Скопируйте `moonloader.dll` в `<game>/plugins/`.
3. Положите `.lua` / `.luac` скрипты в `<game>/scripts/` (подпапки поддерживаются).
4. Запустите игру и проверьте `<game>/scripts/moonloader.log`.

## Минимальный скрипт

```lua
script_name("My Script")
script_author("Me")
script_version("1.0")

function main()
    print("Hello from VCS MoonLoader! " .. jit.version)
    while true do
        wait(1000)
        local x, y, z = getPlayerPos()
        if x then
            print(string.format("player: %.1f %.1f %.1f", x, y, z))
        end
    end
end
```

Пример: `examples/example.lua` — единственный пример в репозитории: заглушки всех событий (`onScriptLoad`, `onScriptTerminate`, `onScriptReload`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onWindowMessage`, `onLoadGame`, `onStartNewGame`, `onSaveGame`, `onPlayerWasted`, `onPlayerRespawn`, `onWeaponFired`, `onMissionPassed`, `onPedKilled`, `onVehicleDestroyed`, `onVoiceCommand`) без логики и пример LuaJIT FFI в `main()`. Он же попадает в `scripts/` релизного ZIP.

## Поддерживаемый Lua API

Метаданные: `script_name`, `script_author`, `script_authors`, `script_version`, `script_version_number`, `script_description`, `script_dependencies`, `script_moonloader`, `script_url`, `script_properties`.

Ядро: `print(...)`, `wait(ms)`, `thisScript()`, `reloadScripts()`, `addEventHandler(event, fn)`, `getTickCount()`, `isKeyDown(vk)`, `isKeyPressed(vk)`, `isMouseButtonDown(btn)`, `isMouseButtonPressed(btn)`, `getMousePos()`, `setMousePos(x, y)`, `setCursorVisible(bool)`, `isCursorVisible()`, `isPlayerPlaying()`, `getPlayerPos()`, `getPlayerPed()`.

LuaJIT: модули `jit`, `bit`, `ffi` уже загружены; `require("ffi")` работает для вызова Win32/игровых функций и описания структур.

Встроенные библиотеки (доступны через `require` в каждом скрипте):

- **LuaSocket 3.1** — `socket` (`tcp`, `udp`, `connect`, `bind`, `select`, `dns`, `gettime`), `socket.http` (`request`), `socket.url`, `socket.headers`, `socket.ftp`, `socket.smtp`, `socket.tp`, `ltn12`, `mime`;
- **Lua CJSON 2.1** — `cjson`, `cjson.safe` (`encode`, `decode`);
- **LPeg 1.0.2** — `lpeg` (`match`, `P`, `R`, `S`, `C`, `Ct`, `Cc`, `V`, `Grammar`);
- **LuaFileSystem 1.9** — `lfs` (`currentdir`, `chdir`, `attributes`, `mkdir`, `rmdir`, `dir`, `touch`, `lock_dir`);
- **LuaSec 1.3.2 + OpenSSL 3.0.16** — `ssl`, `ssl.https` (`https.request`), `ssl.core`, `ssl.context`, `ssl.x509`, `ssl.config`; TLS/HTTPS работает «из коробки».

Пример HTTPS:

```lua
local https = require("ssl.https")
local body, code = https.request("https://example.com/")
print(code, body and #body)
```

`ssl.https` по умолчанию использует `verify = "none"`; для проверки сертификата используйте `ssl.wrap`/`ssl.newcontext` с `verify = "peer"` и `cafile = "путь/к/ca-bundle.pem"` (CA-бандл не встроен).

Библиотеки:

- `script.load(file)`, `script.find(name)`, `script.list()`, `script.get(id)`, `script.this`
- `lua_thread.create(fn, ...)` (у потока есть `status()` и `terminate()`)
- `inicfg.load([defaultTable], [file])`, `inicfg.save(table, [file])` — файлы в `scripts/config/`
- `memory.read(address, size)`, `memory.write(address, value, size, [unprotect])`, `getint8/16/32/64`, `setint8/16/32/64`, `getpointer/setpointer`, `getfloat/setfloat`, `getdouble/setdouble`, `readString/writeString`, `readBytes/writeBytes`, `valid`
- `memory.base([module])`, `memory.module([module])`, `memory.scan(pattern, [start], [end], [limit])`, `memory.find(pattern, [start], [end])`, `memory.protect(addr, size, prot)`, `memory.alloc(size)`, `memory.free(addr)`, `memory.call(addr, ...)`
- `memory.hook(addr, fn)` (MinHook, до 64 хуков, автоснятие при выгрузке), `memory.unhook(id)`, `memory.unhookAll()`, `memory.callOriginal(id, ...)`, `memory.hookEnabled(id, bool)`, `memory.hookStats(id)`; коллбэк `function(original, a, b, c, d, e, f)` — целые/указатели до 6 аргументов, `nil` → вызвать оригинал автоматически, число → подменить возврат; SCM-команды в коллбэке вызывать нельзя, при занятом Lua-локе коллбэк пропускается (`skipped`) и вызывается оригинал
- `game.isPlayerPlaying()`, `game.getPlayerPos()`, `game.getPlayerPed()`, `game.print(...)`
- MoonLoader-style игровое API (полный список player/char/car — в разделе возможностей выше)
- Все SCM-команды глобально и в `scm.*` (`create_car(...)`, `scm.wait(...)`).

### Вариативные SCM-команды

```lua
-- label — смещение SCM-байткода (например, метка main.scm).
start_new_script(label, arg1, arg2, ...)       -- 0x0024, терминатор 0x00 добавляется сам

call(argsCount, outCount, localsBaseIndex, label, arg1, arg2, ...)       -- 0x037B
call_not(argsCount, outCount, localsBaseIndex, label, arg1, arg2, ...)   -- 0x037A
```

`argsCount` должен совпадать с числом оставшихся аргументов. Lua-числа кодируются как 32-битные целые, если они целые и входят в signed 32-bit, иначе как 32-битные float. `scm.int(value)` и `scm.float(value)` задают тип принудительно (например `scm.float(1.0)`); строки кодируются как SCM-строки, булевы — как 0/1. `scm.script_space()` возвращает `baseAddress, size` области скриптов, пока SCM VM доступна (`nil` в главном меню до загрузки сохранения).

### ImGui API

Колбэк регистрируется один раз и вызывается каждый кадр в D3D9 `EndScene`:

```lua
imgui.on_draw(function()
    if imgui.begin_window("Demo", imgui.window_flags.always_auto_resize) then
        imgui.text("Hello from ImGui")
        local value, changed = imgui.slider_float("Value", value or 0.0, 0.0, 10.0)
        if imgui.button("Click") then
            print("clicked")
        end
        imgui.end_window()
    end
end)
```

Функции: `imgui.on_draw(fn)`, `imgui.clear_draw()`, `imgui.is_ready()`, `imgui.begin_window(title, [flags])`, `imgui.end_window()`, `imgui.text(text)`, `imgui.text_colored(text, r, g, b, [a])`, `imgui.text_wrapped(text)`, `imgui.bullet()`, `imgui.bullet_text(text)`, `imgui.separator()`, `imgui.spacing()`, `imgui.new_line()`, `imgui.same_line([offset])`, `imgui.button(label)`, `imgui.small_button(label)`, `imgui.checkbox(label, value)`, `imgui.slider_float(label, value, min, max, [format])`, `imgui.slider_int(label, value, min, max)`, `imgui.drag_float(label, value, speed, [min], [max])`, `imgui.drag_int(label, value, speed, [min], [max])`, `imgui.input_text(label, value, [maxLen])`, `imgui.input_multiline(label, value, [maxLen], [w], [h])`, `imgui.input_int(label, value)`, `imgui.input_float(label, value)`, `imgui.combo(label, currentIndex, items)`, `imgui.progress_bar(fraction, [w], [h], [overlay])`, `imgui.collapsing_header(label)`, `imgui.tree_node(label)`, `imgui.tree_pop()`, `imgui.begin_child(id, [w], [h], [border])`, `imgui.end_child()`, `imgui.begin_tab_bar(id)`, `imgui.end_tab_bar()`, `imgui.begin_tab_item(label)`, `imgui.end_tab_item()`, `imgui.begin_group()`, `imgui.end_group()`, `imgui.set_next_window_pos(x, y, [cond])`, `imgui.set_next_window_size(w, h, [cond])`, `imgui.set_next_window_collapsed(bool, [cond])`, `imgui.get_window_pos()`, `imgui.get_window_size()`, `imgui.calc_text_size(text)`, `imgui.is_item_hovered()`, `imgui.is_item_clicked([button])`, `imgui.color_edit3(label, r, g, b)`, `imgui.push_item_width(width)`, `imgui.pop_item_width()`, `imgui.get_io()`, `imgui.measure_text(text, [size])`.
Изображения и шрифты (внутри `on_draw`): `imgui.load_image(path)` → `id, w, h` или `nil, err` (PNG/JPG/BMP и др.), `imgui.image(id, w, h, [r,g,b,a])`, `imgui.draw_image(id, x, y, w, h, [r,g,b,a])`, `imgui.free_image(id)`, `imgui.load_font(path, size)` → `id` или `nil, err`, `imgui.push_font(id)` / `imgui.pop_font()`.

Отрисовка поверх экрана (foreground draw list): `imgui.draw_line(x1,y1,x2,y2,r,g,b,a,[thickness])`, `imgui.draw_rect(x,y,w,h,r,g,b,a,[thickness],[rounding])`, `imgui.draw_rect_filled(x,y,w,h,r,g,b,a,[rounding])`, `imgui.draw_rect_filled_gradient(x,y,w,h,r1,g1,b1,a1,r2,g2,b2,a2,[vertical])`, `imgui.draw_circle(x,y,radius,r,g,b,a,[thickness])`, `imgui.draw_circle_filled(x,y,radius,r,g,b,a)`, `imgui.draw_ellipse(cx,cy,rx,ry,r,g,b,a,[thickness],[rotation],[segments])`, `imgui.draw_ellipse_filled(cx,cy,rx,ry,r,g,b,a,[rotation],[segments])`, `imgui.draw_arc(cx,cy,radius,startDeg,endDeg,r,g,b,a,[thickness],[segments])`, `imgui.draw_triangle(x1,y1,x2,y2,x3,y3,r,g,b,a,[thickness])`, `imgui.draw_triangle_filled(x1,y1,x2,y2,x3,y3,r,g,b,a)`, `imgui.draw_quad_filled(x1,y1,x2,y2,x3,y3,x4,y4,r,g,b,a)`, `imgui.draw_polyline(points,r,g,b,a,[thickness],[closed])`, `imgui.draw_convex_poly_filled(points,r,g,b,a)`, `imgui.draw_ngon(cx,cy,radius,sides,r,g,b,a,[thickness])`, `imgui.draw_ngon_filled(cx,cy,radius,sides,r,g,b,a)`, `imgui.draw_bezier_cubic(x1,y1,c1x,c1y,c2x,c2y,x2,y2,r,g,b,a,[thickness],[segments])`, `imgui.draw_bezier_quadratic(x1,y1,cx,cy,x2,y2,r,g,b,a,[thickness],[segments])`, `imgui.draw_text(x,y,text,r,g,b,a,[size])`, `imgui.draw_text_centered(cx,cy,text,r,g,b,a,[size])`, `imgui.push_clip_rect(x,y,w,h,[intersect])`, `imgui.pop_clip_rect()`. `points` — массив `{x,y}`. В `get_io()` также есть `mouse_clicked` и `mouse_released` (`left/right/middle`). Константы — в `imgui.window_flags` и `imgui.cond`. Камера: `camera.set_free(x, y, z, yawDeg, pitchDeg)` / `camera.disable_free()` / `camera.is_free()` (game fixed camera, both SCM calls in one script tick), `setGameInputBlocked(bool)`.

Функции ImGui (кроме `on_draw`, `clear_draw`, `is_ready`) можно вызывать только внутри `on_draw`. Колбэк работает на render-потоке; `wait()` в нём использовать нельзя. Также не вызывайте внутри `on_draw` игровое API/SCM-функции (`getPlayerPos`, `getPlayerHealth`, SCM-команды): опрашивайте их в `main()`/`lua_thread` с `wait()` и рисуйте закешированные значения.

## Встроенная консоль (F1)

Нажмите **F1** в главном меню или в игре. Пока консоль открыта, ввод мыши и клавиатуры перехватывается; DirectInput, недавний возврат курсора и клиппинг курсора нейтрализуются, чтобы курсор двигался свободно. После закрытия ввод возвращается игре.

Четыре вкладки:

- **Console** — цветной лог с переносами строк, копированием, Clear / Copy output / Help, ввод команд с **Tab** автодополнением и историей **Up/Down**.
- **Scripts** — таблица загруженных скриптов (ID, имя, статус, файл) с Pause / Resume / Reload / Unload / Edit / Delete, рекурсивный список файлов скриптов с Edit, Load / Reload и Delete, фильтры, Reload all и диалог New Script. Двойной клик открывает файл в редакторе.
- **Editor** — встроенный Lua-редактор файлов в `scripts/`: вкладки файлов, номера строк, подсветка синтаксиса, текущей/ошибочной строки, направляющие отступов, парные скобки и `end`, автосохранение черновиков с восстановлением, моноширинный шрифт. Панель: **Save** (неактивна без изменений, Ctrl+S), **Save & Reload** (Ctrl+Enter, проверяет синтаксис перед сохранением/перезагрузкой), **Reload from disk** и **Close** (подтверждение при несохранённых изменениях). Редактирование: автоотступ, Tab/Shift+Tab для блока, Ctrl+/ комментарий, автопарные скобки/кавычки, undo/redo (Ctrl+Z/Ctrl+Y), Ctrl+колесо — зум, горизонтальная прокрутка. Навигация: Find (Ctrl+F), Find & Replace (Ctrl+H), Go to line (Ctrl+G), Ln/Col в статус-баре, автодополнение API MoonLoader при вводе или Ctrl+Space. Ошибки синтаксиса показываются красной меткой в gutter, подсветкой строки и панелью диагностики с номером строки; закрытие консоли по F1 с изменениями спрашивает, сохранить или сбросить.
- При занятом Lua-локе (скрипт/AI выполняет SCM-вызовы) консоль всё равно открывается и отрисовывается каждый кадр в режиме только просмотра (без подвисаний), а интерактивность возвращается, как только лок освобождается.
- **Live Edit** — управление AI Bridge (по умолчанию сервер выключен; нажмите **Start live edit**): запуск / остановка / перезапуск локального HTTP-сервера, копирование URL, статус, порт, число обработанных запросов и таблица последних запросов ИИ в реальном времени. Вверху вкладки — поле **Write to AI by text...** + кнопка **Send** (текст уходит подключённому ИИ через `POST /api/assistant/text`). Также есть чекбокс **Listen microphone (live)**: включает захват микрофона 16 кГц моно с индикатором уровня; аудио доступно ИИ через `GET /api/mic/latest.wav?seconds=10`, а текст можно передать через `POST /api/voice` в Lua-обработчики `onVoiceCommand(text)`.
- Поля ввода поддерживают Unicode/кириллицу (включая русскую раскладку в Wine).

### Команды консоли

`help` или `help <command>` покажет подробности. Категории:

- **Общие:** `help` (`?`), `commands [filter]`, `clear` (`cls`), `echo <text...>`, `close`, `version`, `status`, `tab <console|scripts|editor|live>`, `fps`
- **Скрипты:** `script` (`scripts`) с подкомандами `list`, `info <name|id>`, `load <file>`, `reload [name|id|all]`, `unload <name|id>`, `pause <name|id>`, `resume <name|id>`, `edit [file|name]`, `files [filter]`, `new <file>`, `dir`, `save`, `delete <file>`; также `reload`, `unload`, `pause`, `resume`
- **Редактор:** `edit [file|name]`, `cat <file>`
- **Отладка:** `player` (адрес педа, script handle и координаты), `mem` (`memory`) с `read`, `write`, `i8`, `i16`, `i32`, `u32`, `f32`, `f64`; `scm` (статус runtime/script space); `lua <code>` (постоянный LuaJIT-интерпретатор, `lua =1+2` возвращает значение, `print` идёт в консоль); `log` (`tail [n]`, `path`, `clear`)

Из скриптов доступно API консоли: `console.exec(command) -> ok, output`, `console.open()`, `console.close()`, `console.is_open()`, `console.clear()`, `console.print(...)`.

## AI Bridge (HTTP API)

MoonLoader запускает локальный HTTP-сервер на **`http://127.0.0.1:38765/`** (порт можно переопределить переменной окружения `MOONLOADER_AI_PORT`), чтобы ИИ-агент мог писать и тестировать скрипты прямо во время работы игры. Сервер слушает только loopback и не имеет аутентификации — не открывайте порт во внешнюю сеть.

Примеры:

```sh
# Статус и список загруженных скриптов
curl http://127.0.0.1:38765/api/status

# Записать Lua-скрипт (сырое тело запроса) и загрузить его
curl -X PUT --data-binary @my_script.lua 'http://127.0.0.1:38765/api/scripts/write?path=my_script.lua'
curl -X POST 'http://127.0.0.1:38765/api/scripts/load?path=my_script.lua'

# Перезаписать и перезагрузить уже загруженный скрипт одним запросом
curl -X PUT --data-binary @my_script.lua 'http://127.0.0.1:38765/api/scripts/write?path=my_script.lua&reload=1'

# Выполнить команду консоли или Lua в консольном интерпретаторе
curl -X POST --data-binary 'player' http://127.0.0.1:38765/api/console/exec
curl -X POST --data-binary '=1+2' http://127.0.0.1:38765/api/lua

# Хвост лога и скриншот текущего кадра (игра + ImGui-оверлей)
curl 'http://127.0.0.1:38765/api/log?lines=200'
curl http://127.0.0.1:38765/api/screenshot -o screenshot.png
```

Эндпоинты:

- `GET /api/status` — версия, порт, пути, доступность SCM/игрока, позиция игрока, состояние консоли, загруженные скрипты.
- `GET /api/scripts` — загруженные скрипты и файлы в `scripts/`.
- `GET /api/scripts/read?path=file.lua` — прочитать файл скрипта.
- `PUT /api/scripts/write?path=file.lua[&reload=1]` — записать исходник Lua из тела запроса и при желании перезагрузить загруженный скрипт.
- `POST /api/scripts/delete?path=file.lua` — выгрузить и удалить скрипт.
- `POST /api/scripts/load?path=file.lua` — загрузить скрипт с диска.
- `POST /api/scripts/reload?path=file.lua` — перезагрузить один скрипт (без `path` — все скрипты).
- `POST /api/scripts/unload?query=name|id|file.lua`, `POST /api/scripts/pause?query=...`, `POST /api/scripts/resume?query=...`.
- `POST /api/console/exec` — выполнить команду консоли (тело или `?cmd=`); возвращает `{"ok":...,"output":...}`.
- `POST /api/lua` — выполнить Lua в постоянном консольном Lua-состоянии (стандартный Lua/библиотеки, без игровых глобалов скриптов; тело или `?code=`); возвращает перехваченный вывод. Для `player`, `scm`, `lua` и других команд используйте `/api/console/exec`.
- `GET /api/log?lines=200` (или `?bytes=65536`) — хвост `moonloader.log`.
- `GET /api/scm/search?q=driveby&limit=60` — поиск по всем 1314 SCM-командам VCS с точными сигнатурами, описанием и именованными параметрами (name/type/direction).
- `GET /api/screenshot` — текущий кадр в `image/png`.
- `POST /api/console/open`, `POST /api/console/close`.
- `POST /api/console/print` — добавить текст в лог игровой консоли (используется для распознанной речи, ответов и действий ИИ).
- `POST /api/assistant/text` — отправить текстовое сообщение подключённому ИИ (поле ввода в Live Edit); `GET /api/assistant/next` — забрать следующее сообщение.
- `GET /api/mic/status` — состояние микрофона, уровень, длительность и устройство.
- `POST /api/mic/start`, `POST /api/mic/stop`, `POST /api/mic/enable?on=1|0` — управление захватом микрофона.
- `GET /api/mic/latest.wav?seconds=10` — последние N секунд (до 30) в WAV 16 кГц моно 16-bit PCM.
- `POST /api/voice` — текст транскрипта; сохраняется как последний голосовой текст и отправляется в Lua-событие `onVoiceCommand(text)`.
- `POST /api/audio/play` — сырое WAV-аудио в теле; асинхронно проигрывается через динамики.
- `POST /api/audio/stop`, `GET /api/audio/status` — остановка/статус воспроизведения.

Вместе эндпоинты микрофона и динамика дают подключённому ИИ полный голосовой цикл: опрос `/api/mic/status` + `/api/mic/latest.wav` → STT → ответ LLM → синтез WAV (Piper/edge-tts и т.п.) → `POST /api/audio/play`.

## Замечания и ограничения

- `start_new_script`, `call` и `call_not` работают с метками SCM-байткода в script space; используйте `scm.script_space()` или метки из `main.scm`. Все 1314 SCM-команд VCS доступны и кодируют операнды нативно.
- В `onExitScript` / `onQuitGame` нельзя делать yield через `wait()` — состояние скрипта завершается. В остальных событиях и `main()` `wait()` разрешён.
- `getPlayerPos()` / `getPlayerPed()` возвращают данные только в игре (в главном меню педа игрока может ещё не быть).
- ImGui рисуется оверлеем в `EndScene`; сообщения мыши и клавиатуры перехватываются, только пока окно ImGui хочет capture. В остальное время ввод игры работает как обычно.
- HUD скриптов и консоль рисуются раздельно: HUD кэшируется при занятом Lua-локе, консоль всегда живая и интерактивная.
- Ошибки скриптов во время выполнения пишутся в `scripts/moonloader.log` и не завершают игру.

## Сторонние компоненты

- LuaJIT 2.1 (MIT) — `third_party/luajit/`.
- Dear ImGui 1.92 (MIT) — `third_party/imgui/`.
- MinHook (BSD 2-Clause) — `third_party/minhook/`.
- LuaSocket 3.1 (MIT) — `third_party/luasocket/`.
- Lua CJSON 2.1 (MIT) — `third_party/lua-cjson/`.
- LPeg 1.0.2 (MIT) — `third_party/lpeg/`.
- LuaFileSystem 1.9 (MIT) — `third_party/luafilesystem/`.
- LuaSec 1.3.2 (MIT) — `third_party/luasec/`.
- OpenSSL 3.0.16 (Apache-2.0) — `third_party/openssl/` (статически слинкован).
- Заголовки загрузчика в `include/` — ветка `include` submodule gtavcs20-plugin-loader (включён только этот каталог; API v3).
