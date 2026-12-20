---
title: VCS20 MoonLoader — Русский
---


# GTA Vice City Stories 20th Anniversary Edition — MoonLoader

MoonLoader-совместимый Lua-плагин для **GTA Vice City Stories 20th Anniversary Edition** (PC, x64). Позволяет писать скрипты на LuaJIT 2.1 с доступом к SCM-командам игры, памяти, ImGui-оверлею и встроенной консоли с редактором кода.

Плагин работает через [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader) (API v3).

## Голосовой ИИ-ассистент

В каталоге [`assistant/`](https://github.com/0xcds4r/gtavcs20-moonloader/tree/main/assistant) находится готовый голосовой/текстовый ассистент для AI Bridge (Whisper.cpp + OpenCode-агент + Piper/edge-tts): он создаёт творческие сценарии в игре голосом или текстом, проверяет логи и скриншоты, поддерживает перебивание и уточнения. Быстрый старт: `bash assistant/setup.sh && bash assistant/run.sh`, подробности — в `assistant/README.md`.

## Возможности

- **LuaJIT 2.1**: JIT, `ffi`, `jit`, `bit`, совместимость с Lua 5.2.
- **Изолированные скрипты**: у каждого скрипта свой `lua_State`, загружаются из `<game>/scripts/` рекурсивно (`*.lua`, `*.luac`).
- **Корутины**: `main()` и `lua_thread` поддерживают `wait(ms)`, `wait(0)` (один кадр), `wait(-1)` (остановить до внешнего возобновления).
- **Все 1314 SCM-команд VCS**: глобально и в таблице `scm`, включая вариативные `start_new_script`, `call`, `call_not`; метаданные, поиск, описание и динамический вызов (`scm.find/describe/invoke`).
- **Состояние игры**: `game.getState()`, `game.state`, `game.isGameLoaded()`, `game.isMenuActive()`, `game.skipIntro()`; `isPlayerPlaying()` учитывает реальную загрузку игры, а не только наличие педа.
- **Игровое API**: игрок, персонажи, машины, деньги, здоровье, координаты, условия, розыск, оружие, блипы, время суток; `char.getPointer(handle)` и `game.offsets` для нативной памяти. Координаты и параметры сущностей по возможности берутся через SCM-команды, нативный доступ к памяти используется как fallback.
- **Память и хуки**: `memory.read/write/scan/find/protect/alloc/free/call`, `readString/writeString`, `getdouble/setdouble`, `getint64/setint64`, `getpointer/setpointer`; `memory.hook` через MinHook (до 64 хуков, автоснятие при выгрузке скрипта).
- **Ввод**: `isKeyDown/isKeyPressed/isKeyReleased/isKeyUp`, `isMouseButtonDown/isMouseButtonPressed/isMouseButtonReleased`, `getMousePos/setMousePos`, `setCursorVisible/isCursorVisible` и таблица `input` с `keyState`/`mouseButtonState`; снимок ввода обновляется раз за тик и общий для всех скриптов; `imgui.get_io()` внутри `imgui.on_draw`.
- **ImGui 1.92**: окна, кнопки, слайдеры, вкладки, ввод текста, `imgui.on_draw(fn)`. Рендер в `EndScene` D3D9.
- **Встроенная консоль (F1)**: лог, менеджер скриптов, Lua-редактор с подсветкой синтаксиса, автодополнением, поиском/заменой, переходами по строкам и автосохранением черновиков.
- **Конфиги и события**: `inicfg`, `addEventHandler`, `removeEventHandler`, метаданные скриптов. `require()` подхватывает модули из `<game>/scripts/`.
- **Логи**: `<game>/scripts/moonloader.log`.
- **AI Bridge (выключен по умолчанию; включается в F1 → Live Edit → Start live edit или `MOONLOADER_AI_AUTOSTART=1`)**: локальный HTTP API на `http://127.0.0.1:38765/` для ИИ-агентов — запись/чтение/загрузка/перезагрузка/выгрузка скриптов, выполнение консоли/Lua, чтение логов и PNG-скриншоты.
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

Пример лежит в `examples/example.lua`: заглушки всех событий (`onScriptLoad`, `onScriptTerminate`, `onScriptReload`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onWindowMessage`, `onLoadGame`, `onStartNewGame`, `onSaveGame`, `onPlayerWasted`, `onPlayerRespawn`, `onWeaponFired`, `onMissionPassed`, `onPedKilled`, `onVehicleDestroyed`, `onVoiceCommand`) без логики и пример LuaJIT FFI в `main()`. Он же копируется в `scripts/` релизного ZIP и устанавливается `install.ps1`/`install.cmd`.

## Структура скрипта

### Метаданные

`script_name`, `script_author`, `script_authors`, `script_version`, `script_version_number`, `script_description`, `script_dependencies`, `script_moonloader`, `script_url`, `script_properties`.

### События

`onScriptLoad`, `onScriptTerminate`, `onScriptReload(script)`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onWindowMessage(msg, wparam, lparam)` (сообщения WndProc игры, доставляются в worker-поток; очередь до 256 сообщений), а также игровые события жизненного цикла `onLoadGame()`, `onStartNewGame()` и `onSaveGame(slot)` (слот 0-based), а также геймплейные события `onPlayerWasted()`, `onPlayerRespawn()`, `onWeaponFired(weapon, ammo)`, `onMissionPassed()`, `onPedKilled(handle)`, `onVehicleDestroyed(handle)`, `onVoiceCommand()`. Полный список обработчиков с сигнатурами — в `examples/example.lua`. Также доступны `addEventHandler(name, fn)` и `removeEventHandler(name, fn)` (возвращает число удалённых обработчиков). Обработчики можно добавлять из `main()`, событий и `lua_thread`; жизненные события доставляются в worker-поток плагина при загрузке сейва (`GenericLoad`), старте новой игры и успешном сохранении (`SaveSlot`).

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

У потока есть методы `status()` (`"running"`, `"paused"`, `"dead"`), `terminate()` и `resume()` (возобновляет припаркованный через `wait(-1)` поток на следующем тике); после завершения/удаления потока объект остаётся безопасным (`status()` → `"dead"`).

## Игровое API

Доступно глобально и через таблицы `game`, `player`, `char`, `car`.

### Игрок

| Функция | Описание |
| --- | --- |
| `isPlayerPlaying()` | Игра в состоянии `PLAYING_GAME` и пед игрока доступен (false в меню и во время загрузки) |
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
| `isPlayerInCar(car)` / `player.isInCar(car)` | Игрок находится в указанной машине (`is_char_in_car`) |
| `isPlayerDead()`, `isPlayerAlive()` | Проверка состояния |
| `getPlayerMoney()`, `setPlayerMoney(v)`, `addPlayerMoney(v)` | Деньги |
| `player.setFrozen(bool)` / `freezePlayer(bool)` | Заморозить/разморозить позицию игрока (`freeze_char_position`) |
| `player.setFastReload(bool)` / `setPlayerFastReload(bool)` | Быстрая перезарядка |
| `player.setInfiniteSprint(bool)` / `setPlayerNeverTired(bool)` | Бесконечная выносливость |
| `player.setControlEnabled(bool)` | Включить/выключить управление игроком |
| `player.addArmour(n)` / `addArmor(n)` | Добавить броню |
| `player.getWantedLevel()`, `setWantedLevel(n)`, `clearWantedLevel()`, `setMaxWantedLevel(n)` | Уровень розыска (`store_wanted_level` / `alter_wanted_level` / `clear_wanted_level`); есть глобальные алиасы `getPlayerWantedLevel/setPlayerWantedLevel/clearPlayerWantedLevel`; `player.isWantedLevelGreater(n)` / `isPlayerWantedLevelGreater(n)` — условие `is_wanted_level_greater` |
| `game.setMaxWantedLevel(n)` | Максимальный уровень розыска |
| `player.giveWeapon(id, [ammo])`, `removeWeapons()`, `setCurrentWeapon(id)` | Оружие игрока |
| `player.increaseMaxHealth(n)`, `increaseMaxArmour(n)` | Увеличить максимум здоровья/брони |
| `player.getCurrentWeapon()`, `getAmmoInWeapon(id)`, `hasWeapon(id)` | Текущее оружие, патроны и наличие оружия |

### Персонажи (`char`)

`getCharPos(h)` / `setCharPos(h, x, y, z)`, `getCharCoordinates` / `setCharCoordinates`, `getCharHealth(h)` / `setCharHealth(h, v)`, `getCharArmour(h)`, `getCharHeading(h)` / `setCharHeading(h, v)`, `getCharCar(h)`, `isCharOnFoot(h)`, `isCharInAnyCar(h)`, `isCharDead(h)`, `isCharStillAlive(h)`, `getCharPointer(h)` → нативный указатель на `CPed` (или `nil`, если хендл невалиден). Дополнительно: `char.exists(h)`, `char.delete(h)`, `char.setAccuracy(h, n)`, `char.killOnFoot(h, target)`, `char.setForcedThreat(h, target)`, `char.addArmour(h, n)`, `char.setMaxHealth(h, n)`, `char.giveWeapon(h, id, [ammo])`, `char.removeWeapons(h)`, `char.setFrozen(h, bool)`, `char.getCurrentWeapon(h)`, `char.getAmmoInWeapon(h, id)`, `char.hasWeapon(h, id)`, `char.isOnScreen(h)`, `char.isShooting(h)`, `char.isStopped(h)`, `char.isInControl(h)`, `char.isInWater(h)`, `char.isDrowning(h)`, `char.isOnFire(h)`, `char.isDucking(h)`, `char.isInCar(h, car)`, `char.isInModel(h, model)`, `char.isModel(h, model)`.

### Машины (`car`)

`getCarPos(h)` / `setCarPos(h, x, y, z)`, `getCarCoordinates` / `setCarCoordinates`, `getCarHealth(h)` / `setCarHealth(h, v)`, `getCarHeading(h)` / `setCarHeading(h, v)`, `getCarModel(h)`, `getCarSpeed(h)`, `deleteCar(h)`, `markCarAsNoLongerNeeded(h)`. Дополнительно: `car.exists(h)`, `car.delete(h)`, `car.getColours(h)` → `primary, secondary`, `car.setColours(h, primary, [secondary])` / `setColor`, `car.isModel(h, model)`, `car.getMaxHealth(h)` / `car.setMaxHealth(h, v)`, условия `car.isOnScreen/isDead/isOnFire/isUpsidedown/isStuck/isVisiblyDamaged/isInWater/isStopped/isInAir(h)`, `car.getDriver(h)`, `car.getPassenger(h, seat)`, `car.getPassengerCount(h)`, `car.getMaxPassengerCount(h)` (пустые места/водитель → `nil`).

### Спавн транспорта и персонажей

- `game.loadModel(model, [timeoutMs=3000])` — запросить модель и дождаться `has_model_loaded` (до таймаута).
- `car.create(model, x, y, z, [heading=0], [timeoutMs=3000])` / `car.spawn(...)` / `spawnCar(...)` → хендл или `nil, err`; загружает модель, вызывает `create_car`, при необходимости ставит `set_car_heading`.
- `char.create(model, x, y, z, [pedType=4], [heading=0], [timeoutMs=3000])` / `char.spawn(...)` / `spawnChar(...)` → хендл или `nil, err`; загружает модель, вызывает `create_char` (аргументы `pedType, model, x, y, z`), ставит `set_char_heading`.
- Пример: `local car = car.create(270, x, y, z, 90.0)` (270 — Infernus), `local ped = char.create(14, x, y, z, 4, 180.0)`.

Таблицы `player`, `char`, `car` также поддерживают короткие алиасы методов: `getPos/setPos/getCoordinates/setCoordinates`, `getHealth/setHealth`, `getArmour`, `getHeading/setHeading`, `getCar`, `getPointer`; у `car` — `getModel`, `getSpeed`, `getHeading/setHeading`; у `player` — `isPlaying`, `getMoney/setMoney/addMoney`.

### Объекты (`object`)

`object.create(model, x, y, z, [timeout])` / `createObject(...)`, `object.createNoOffset(model, x, y, z)`, `createObjectNoOffset(...)` → хендл или `nil`; `object.exists(h)`, `object.delete(h)`, `object.getPos(h)` / `getCoordinates(h)`, `object.setPos(h, x, y, z)`, `object.getHeading(h)`, `object.setHeading(h, deg)`, `object.setVelocity(h, vx, vy, vz)`, `object.addVelocity(h, vx, vy, vz)`, `object.setCollision(h, bool)`, `object.setDynamic(h, bool)`, `object.setDrawLast(h, bool)`, `object.markAsNoLongerNeeded(h)`, `object.dontRemove(h)`, `object.isOnScreen(h)`, `object.getHealth(h)` / `object.setHealth(h, v)`, `object.isInWater(h)`, `object.isAlive(h)`. Глобальные алиасы: `createObject`, `createObjectNoOffset`, `deleteObject`, `doesObjectExist`, `getObjectPos`, `setObjectPos`, `getObjectHeading`, `setObjectHeading`.

### Пикапы (`pickup`)

Производительность: `game.getPerformanceStats()` возвращает таблицу со счётчиками `tickCount/tickAvgMs/tickMaxMs`, `gameplayPollCount/gameplayPollAvgMs/gameplayPollMaxMs`, `scmInvokeCount/scmInvokeAvgMs/scmInvokeMaxMs`, а также `trackedPeds/trackedVehicles/trackedObjects/scriptCount`; `game.resetPerformanceStats()` сбрасывает счётчики. Геймплейные события читают здоровье педов/машин напрямую из памяти (без SCM-вызовов на каждую сущность), поэтому стоимость опроса не растёт с числом отслеживаемых сущностей.

Пулы и OOP-обёртки: `game.getPeds/getVehicles/getObjects([limit])` → хендлы сущностей из нативных пулов CPed/CVehicle/CObject, `game.getNearbyPeds/getNearbyVehicles/getNearbyObjects(x, y, z, radius, [limit])` → ближайшие по расстоянию; `game.getTrackedPeds/getTrackedVehicles/getTrackedObjects` — отслеживаемые сущности (`char.create`/`car.create`/`object.create` регистрируются автоматически; для событий `onPedKilled`/`onVehicleDestroyed`). Обёртки: `char.wrap(handle)` → объект `Ped` (`:getPos/setPos`, `:getHealth/setHealth`, `:getArmour`, `:getHeading/setHeading`, `:getCar`, `:isDead/:isAlive`, `:exists/:isValid/:delete`, `:setFrozen`, оружие, `:getPointer`), `car.wrap(handle)` → `Vehicle` (`:getPos/setPos`, `:getHealth/setHealth`, `:getMaxHealth/setMaxHealth`, `:getHeading/setHeading`, `:getModel`, `:getSpeed`, `:getColours/setColours`, `:getDriver/:getPassenger`, условия, `:delete`), `object.wrap(handle)` → `Object`, `player.getPed()` и `player.getVehicle()` возвращают обёртки; у всех `:getHandle()`.

`pickup.create(model, pickupType, x, y, z, [timeout])` → хендл или `nil, err`; `pickup.createMoney(x, y, z, cash)`; `pickup.createWithAmmo(model, pickupType, ammo, x, y, z, [timeout])` → хендл или `nil, err`; `pickup.hasBeenCollected(h)`; `pickup.remove(h)`; `pickup.addBlip(h)` → хендл блипа или `nil`.

### Миссии, аудио и интерьеры

- **`mission`**: `canPlayerStart(handle)` (условие), `isMissionScript()`, `registerGiven()`, `registerPassed(gxtKey)`, `registerOddjobPassed()`, `setTotalMissions(n)`, `playPassedTune(soundId)`, `loadText(tableName)`, `restartCritical(x, y, z, [heading])`.
- **`audio`**: `playAt(x, y, z, soundId)`, `playContinuous(x, y, z, soundId)` → хендл или `nil`, `stop(handle)`, `getRadioChannel()`, `setRadioChannel(channel, [startFromMs])`, `playPoliceRadio(x, y, z)`, `hasMissionAudioLoaded(slot)`, `hasMissionAudioFinished(slot)`, `getFreeMissionAudioSlot()`, `getMissionAudioBusyCount()`, `loadMissionAudio(slot, name)`, `playMissionAudio(slot, enable)`, `setMissionAudioPosition(slot, x, y, z)`, `clearMissionAudio(slot)`, `getMissionAudioDuration(slot)`.
- **`interior`**: `getRadius(id)` → число или `nil`, `getPosition(id)` → `x, y, z` или `nil`.

### Прочее

`getGameTimer()`, `getGroundZ(x, y, z)`, `game.requestModel(id)`, `game.isModelLoaded(id)`, `game.markModelAsNoLongerNeeded(id)` / `releaseModel(id)`, `game.clearArea(x, y, z, radius, [flags])`, `game.setTimeOfDay(hour, minute)`, `game.getTimeOfDay()` / `getTimeOfDay()` → `hour, minute`, `game.forceWeather(id)`, `game.releaseWeather()`, `game.forceWeatherNow(id)`, `game.addExplosion(x, y, z, type)`, `game.playSoundAt(x, y, z, id)`, `game.isPointOnScreen(x, y, z, [radius])`, `game.getState()`, `game.isGameLoaded()` / `game.isLoaded()`, `game.isMenuActive()`, `game.skipIntro()`.

`game.state`: `STARTUP=0`, `INIT_LOGO_MPEG=1`, `LOGO_MPEG=2`, `INIT_INTRO_MPEG=3`, `INTRO_MPEG=4`, `INIT_ONCE=5`, `INIT_FRONTEND=6`, `FRONTEND=7`, `INIT_PLAYING_GAME=8`, `PLAYING_GAME=9`. `game.isGameLoaded()` — состояние `PLAYING_GAME`, `m_bGameNotLoaded == false` и игрок доступен. При наличии `scripts/autoload.lua` плагин выставляет `gbNoMovies` ещё до полной инициализации, а `game.skipIntro()` выставляет только `gbNoMovies` — машина состояний стартует сразу с `INIT_ONCE`, не запуская лого/интро (вызывать как можно раньше, например из `main()`). Флаг пропуска ожидания видео намеренно не трогается, иначе уже запущенный ролик может продолжать рисоваться поверх загрузки/игры.

### Загрузка сохранения из скрипта

- `game.loadSave(slot) -> bool` — поставить в очередь загрузку слота (0 = `GTAVCSsf1.b`); запрос выполняется на игровом потоке в главном меню (через хук `rsFRONTENDIDLE`) той же последовательностью, что и пункт Load Game: проверка слота, `DoSettingsBeforeStartingAGame`, `m_bWantToRestart`, `m_bWantToLoad`. Если идёт загрузка/игра, запрос остаётся в очереди до появления главного меню. Повторный запрос до выполнения вернёт `false`.
- `game.getLoadStatus() -> "idle" | "pending" | "scheduled" | "no_valid_save" | "failed"`; после успешной загрузки (событие `onLoadGame`) возвращается в `idle`.
- `game.cancelLoadSave()` — отменить ожидающий запрос.
- `game.saveGame(slot) -> bool` — поставить в очередь сохранение в слот `0..7`; запись выполняется на игровом потоке (`SaveSlot`/`GenericSave`), после успеха рассылается событие `onSaveGame(slot)`. Повторный запрос до завершения вернёт `false`.
- `game.getSaveStatus() -> "idle" | "pending" | "saved" | "failed"`, `game.cancelSaveGame()` — отменить ожидающее сохранение.
- `game.trackPed(handle)` / `game.untrackPed(handle)`, `game.trackVehicle(handle)` / `game.untrackVehicle(handle)` — добавить сущность в явное отслеживание (сущности из `char.create`/`car.create` отслеживаются автоматически). События `onPedKilled`/`onVehicleDestroyed` по умолчанию охватывают все педы/машины из нативных пулов; отключается через `game.setGlobalEntityEvents(false)`, проверяется `game.getGlobalEntityEvents()`.
- `game.getSaveDirectory() -> string`, `game.isSaveSlotValid(slot) -> bool`, `game.getSaveSlotInfo(slot) -> table` (`slot`, `path`, `exists`, `valid`, `size`, `modified`), `game.deleteSaveSlot(slot) -> bool` — работа с файлами сохранений `GTAVCSsf1.b..GTAVCSsf8.b` в `Documents\GTA Vice City Stories User Files`.

Пример автозагрузки первого слота с пропуском вступлений:

```lua
function main()
    game.skipIntro()
    game.loadSave(0)
end
```

### HUD и блипы

- `hud.setVisible(bool)` — показать/скрыть HUD (`display_hud`);
- `hud.setRadarVisible(bool)` — показать/скрыть радар (`display_radar`);
- `blip.addForCar(car)`, `blip.addForCoord(x, y, z)`, `blip.addForChar(h)`, `blip.addForObject(h)`, `blip.addSpriteForCoord(x, y, z, icon)` → хендл блипа или `nil` (также глобальные `addBlipForCar`, `addBlipForCoord`);
- `blip.setColor(blip, color)`, `blip.setScale(blip, scale)`, `blip.setDimmed(blip, bool)`, `blip.setDisplay(blip, mode)`, `blip.remove(blip)`, `blip.clearAll()` (также `removeBlip`, `clearAllRadarBlips`).

### Камера

- `camera.set_free(x, y, z, yawDeg, pitchDeg[, rollDeg])` / `camera.set_pose(...)` — включить/обновить фиксированную камеру: обе SCM-команды (`set_fixed_camera_position` + `point_camera_at_point` с `JUMP_CUT`) отправляются за один тик игрового скрипта;
- `camera.disable_free()` / `camera.restore()` — вернуть игровую камеру (`restore_camera`);
- `camera.is_free()` — активна ли свободная камера;
- Все функции возвращают `ok, err` (без исключений).

`setGameInputBlocked(bool)` — блокирует DirectInput игры без ImGui-курсора; `isWindowFocused()` — проверяет, что окно игры в фокусе (ввод в Lua-функциях `isKeyDown`/`isKeyPressed`/мышь уже ограничен активным окном).

Таблица `game.offsets` содержит известные смещения полей VCS для нативной памяти: `positionX/Y/Z` (`0x38/0x3C/0x40`), `pedInVehicleFlag` (`0x4E0`), `pedVehiclePointer` (`0x4D8`), `poolEntityStride` (`0x970`).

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

Для любой из 1314 команд есть безопасная обёртка без `pcall`:

```lua
local ok, x, y, z = scm.safe.get_char_coordinates(getPlayerChar())
if ok then print(x, y, z) else print("SCM error:", y) end
```

`scm.safe.<команда>(...)` возвращает `true, результаты…` при успехе или `false, ошибка` при ошибке/исключении.

### Метаданные, поиск и динамический вызов

```lua
print(scm.count)                         -- 1314
local info = scm.describe("create_car")  -- или scm.describe(0x0048)
print(info.description, info.inputCount, info.outputCount, info.variadic)
for _, arg in ipairs(info.inputs) do print(arg.name, arg.type) end
for _, out in ipairs(info.outputs) do print(out.name, out.type) end

local hits = scm.find("wanted", 20)      -- поиск по имени/опкоду/описанию
local ok, handle = scm.invokeSafe("create_car", 116, 0.0, 0.0, 10.0)
local ok2, money = scm.safe.store_score(getPlayerChar())
```

{% raw %}`scm.describe` возвращает таблицу `{name, opcode, args, types, outputMask, condition, variadic, inputCount, outputCount, description, inputNames, inputTypes, outputNames, outputTypes, inputs = {{name, type}, ...}, outputs = {{name, type}, ...}}` или `nil, err`.{% endraw %} `scm.invoke(name, ...)` вызывает команду по строковому имени (синтаксис аргументов как у одноимённой функции); `scm.invokeSafe` — безопасный вариант без `pcall`.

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

Основные функции: `imgui.on_draw(fn)`, `imgui.clear_draw()`, `imgui.is_ready()`, окна/дочерние окна, текст, кнопки, чекбоксы, слайдеры, drag, input, combo, progress bar, деревья, вкладки, группы, позиционирование и размеры окон (`get_window_pos/size`, `get_content_region_avail`, `get_cursor_pos/set_cursor_pos`, `dummy`, `is_item_active`, `is_window_collapsed`; после `set_cursor_pos` добавьте элемент, например `imgui.dummy(1, 1)`), `imgui.get_io()`. Константы — в `imgui.window_flags` и `imgui.cond`.

Функции ImGui (кроме `on_draw`, `clear_draw`, `is_ready`) можно вызывать только внутри `on_draw`. Колбэк выполняется на render-потоке; `wait()` внутри него использовать нельзя. Также не вызывайте в `on_draw` игровое API/SCM-функции (`getPlayerPos`, `getPlayerHealth`, SCM-команды): опрашивайте их в `main()`/`lua_thread` с `wait()` и рисуйте закешированные значения.

Отрисовка идёт в `EndScene` D3D9. HUD скриптов и консоль рисуются раздельно: HUD обновляется при свободном Lua-локе и кэшируется, а при занятом локе проигрывается из кэша; консоль всегда рисуется свежим кадром без Lua-лока, поэтому F1 не лагает и не мерцает, а HUD не пропадает.

## Встроенная консоль (F1)

Нажмите **F1** в главном меню или в игре. Поля ввода поддерживают Unicode/кириллицу (включая русскую раскладку в Wine). Пока консоль открыта, ввод мыши и клавиатуры перехватывается; DirectInput и блокировка курсора игрой отключаются, чтобы курсор свободно двигался. При закрытии ввод возвращается игре.

Вкладки:

- **Console** — цветной лог с фильтрами All/Info/Warnings/Errors, копированием, очисткой, историей команд и автодополнением по Tab.
- **Scripts** — список загруженных скриптов (ID, имя, статус, файл) с действиями Pause / Resume / Reload / Unload / Edit / Delete, список файлов в `scripts/` с фильтром, кнопками Load/Reload/Delete, New Script и Reload all.
- **Editor** — встроенный Lua-редактор: вкладки файлов, номера строк, подсветка синтаксиса, подсветка текущей/ошибочной строки, направляющие отступов, парные скобки и `end`, черновики с восстановлением, моноширинный шрифт.
  - **Сочетания клавиш**: Ctrl+S — сохранить, Ctrl+Enter — сохранить и перезагрузить скрипт, Ctrl+F — найти, Ctrl+H — заменить, Ctrl+G — перейти к строке, Ctrl+/ — закомментировать, Ctrl+Z / Ctrl+Y — отменить/повторить, Ctrl+Space — автодополнение, Ctrl+колесо — масштаб.
  - При закрытии с несохранёнными изменениями появляется подтверждение (сохранить/отменить/закрыть без сохранения).
- **Live Edit** — управление AI Bridge (по умолчанию сервер выключен; нажмите **Start live edit**): запуск / остановка / перезапуск локального HTTP-сервера, копирование URL, статус, порт, число обработанных запросов и таблица последних запросов ИИ в реальном времени. Вверху — поле **Write to AI by text...** + **Send** (сообщение уходит подключённому ИИ через `POST /api/assistant/text` и появляется в логе как `[Text] ...`). Также есть чекбокс **Listen microphone (live)**: захват микрофона 16 кГц моно с индикатором уровня; аудио доступно через `GET /api/mic/latest.wav?seconds=10`, а текст можно передать через `POST /api/voice` в Lua-обработчики `onVoiceCommand(text)`.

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

- **`script`**: `script.load(file)`, `script.find(name)`, `script.list()`, `script.get(id)`, `script.this`; у скрипта есть свойства и методы `pause`, `resume`, `unload`, `reload`, `isValid`. Свойства метаданных: `name`, `author`, `authors`, `version`, `versionNumber`, `description`, `url`, `moonloaderVersion`, `dependencies`, `properties`, `path`, `filename`, `id`, `status`. У выгруженного скрипта объект остаётся безопасным: `status == "dead"`, `isValid() == false`, `id` доступен, а методы — no-op.
- **`inicfg`**: `inicfg.load([defaultTable], [file])`, `inicfg.save(table, [file])`. Файлы хранятся в `scripts/config/`.
- **ImGui-меню со свободным курсором**: `imgui.set_input_capture(true/false)` включает/выключает перехват мыши/клавиатуры и курсор для собственных меню; сбрасывается при выгрузке скрипта.
- **Утилиты**: `print(...)`, `wait(ms)`, `thisScript()`, `reloadScripts()`, `addEventHandler(event, fn)`, `removeEventHandler(event, fn)`, `getTickCount()`.
- **Модули**: `package.path` уже включает `<game>/scripts/?.lua` и `<game>/scripts/?/init.lua`, поэтому `require("mymodule")` находит файл `scripts/mymodule.lua`.
- **LuaJIT**: `require("ffi")`, `jit`, `bit` доступны сразу — через FFI можно работать с произвольными структурами и вызывать Win32/игровые функции по адресам.
- **Общее состояние**: `shared` (`shared.set/get/remove/clear/keys`, также `require("shared")`) — скалярные значения (число/строка/булево), общие для всех скриптов и переживающие reload отдельного скрипта.
- **Встроенные Lua-библиотеки** (регистрируются в `package.preload` каждого скрипта, работают через обычный `require`):
  - **LuaSocket 3.1** (`socket`): `socket.tcp`, `socket.udp`, `socket.connect`, `socket.bind`, `socket.select`, `socket.dns`, `socket.gettime`; модули `socket.http` (`http.request`), `socket.url`, `socket.headers`, `socket.ftp`, `socket.smtp`, `socket.tp`, `ltn12`, `mime` (base64/quoted-printable);
  - **Lua CJSON 2.1** (`cjson`, `cjson.safe`): `cjson.encode(value)`, `cjson.decode(str)`;
  - **LPeg 1.0.2** (`lpeg`): `lpeg.match(pattern, subject)`, `lpeg.P/R/S/C/Ct/Cc/V/Grammar` — парсеры и RE-подобные грамматики;
  - **LuaFileSystem 1.9** (`lfs`): `lfs.currentdir`, `lfs.chdir`, `lfs.attributes`, `lfs.symlinkattributes`, `lfs.mkdir`, `lfs.rmdir`, `lfs.dir`, `lfs.touch`, `lfs.lock_dir`;
  - **LuaSec 1.3.2 + OpenSSL 3.0.16** (`ssl`, `ssl.https`, `ssl.core`, `ssl.context`, `ssl.x509`, `ssl.config`): TLS/HTTPS, `https.request(url)`.
- **Lua 5.2 compat**: `goto`, `__len` и часть стандартных функций 5.2.
- **Встроенные библиотеки доступны из Lua-скриптов**; `ssl.https` по умолчанию использует `verify = "none"` — для проверки сертификата передайте `verify = "peer"` и `cafile` через `ssl.wrap`/`ssl.newcontext` (CA-бандл не встроен).

Пример работы с сетью и JSON:

```lua
local http = require("socket.http")
local cjson = require("cjson")
local lfs = require("lfs")
local lpeg = require("lpeg")

local body, code = http.request("http://127.0.0.1:38765/api/status")
if code == 200 then
    local status = cjson.decode(body)
    print("bridge version:", status.version)
end
print("cwd:", lfs.currentdir())
print("lpeg:", lpeg.match(lpeg.P("48 8B") * lpeg.P(1)^0, "48 8B 05"))
```

### Ввод и курсор

| Функция | Описание |
| --- | --- |
| `isKeyDown(vk)` / `isKeyUp(vk)` | Клавиша зажата / отпущена (`GetAsyncKeyState`, VK-код, например `0x45` для E) |
| `isKeyPressed(vk)` / `isKeyReleased(vk)` | Фронт нажатия / отпускания; снимок обновляется раз за тик Lua-движка и общий для всех скриптов (при потере фокуса окна сбрасывается) |
| `isMouseButtonDown(btn)` / `isMouseButtonPressed(btn)` / `isMouseButtonReleased(btn)` | Кнопки мыши: `0`/`"left"`, `1`/`"right"`, `2`/`"middle"` (также `"1"`, `"2"`, `"3"`) |
| `getScreenResolution()` → `w, h` | Размер клиентской области окна игры (также `input.getScreenResolution`) |
| `doesFileExist(path)` → `bool` | Проверить существование файла (директории возвращают `false`) |
| `doesDirectoryExist(path)` → `bool` | Проверить существование каталога |
| `game.getZoneName(x, y, z)` / `getZoneName(x, y, z)` / `getPlayerZone()` / `player.getZone()` → `string` / `nil` | Название района по координатам или текущей позиции игрока (SCM `get_name_of_zone`) |
| `getPluginDirectory()` → `string` | Каталог плагина (`plugins/`) |
| `getMoonloaderVersion()` → `string` | Версия MoonLoader (например, `1.7.6`) |
| `getWorkingDirectory([simple])` → `string` | Каталог игры с завершающим `\`; при `simple = true` — только имя папки игры |
| `getGameDirectory()` / `getScriptsDirectory()` / `getConfigDirectory()` → `string` | Абсолютные пути каталогов игры, скриптов и конфигов |
| `getMousePos()` / `getCursorPos()` → `x, y` | Позиция курсора в клиентских координатах окна игры (`nil`, если курсор недоступен) |
| `setMousePos(x, y)` / `setCursorPos(x, y)` → `bool` | Переместить курсор в клиентские координаты окна |
| `setCursorVisible(visible)`, `isCursorVisible()` | Показать/скрыть системный курсор и проверить видимость |

Алиасы `isKeyJustPressed`/`wasKeyPressed` (то же, что `isKeyPressed`) и `isKeyJustReleased`/`wasKeyReleased` доступны глобально и в `input`. Таблица `input` дублирует эти функции (`input.isKeyDown`, `input.isKeyPressed`, `input.isKeyReleased`, `input.isKeyUp`, `input.keyState(vk) -> down, pressed, released`, `input.isAnyKeyDown()`, `input.getDownKeys()`, `input.isMouseButton*`, `input.mouseButtonState(btn) -> down, pressed, released`, `input.getMousePos/setMousePos` и алиасы `getCursorPos/setCursorPos`, `input.setCursorVisible/isCursorVisible`, `input.isWindowFocused`, `input.getScreenResolution`).

Внутри `imgui.on_draw` также доступен `local io = imgui.get_io()`: `io.mouse_pos {x, y}`, `io.mouse_down {left, right, middle}`, `io.mouse_clicked`, `io.mouse_released`, `io.mouse_wheel`, `io.display_size {w, h}`, `io.delta_time`, `io.want_capture_mouse`, `io.want_capture_keyboard`.

Изображения и шрифты: `imgui.load_image(path)` → `id, width, height` или `nil, err` (PNG/JPG/BMP и др. через stb_image), `imgui.image(id, w, h, [r,g,b,a])` (виджет окна), `imgui.draw_image(id, x, y, w, h, [r,g,b,a])` (поверх экрана), `imgui.free_image(id)`; `imgui.load_font(path, size)` → `id` или `nil, err`, `imgui.push_font(id)` / `imgui.pop_font()`. Все вызовы — внутри `on_draw`.

Отрисовка поверх экрана: `imgui.draw_line`, `draw_rect`, `draw_rect_filled`, `draw_rect_filled_gradient`, `draw_circle`, `draw_circle_filled`, `draw_ellipse`, `draw_ellipse_filled`, `draw_arc`, `draw_triangle`, `draw_triangle_filled`, `draw_quad_filled`, `draw_polyline`, `draw_convex_poly_filled`, `draw_ngon`, `draw_ngon_filled`, `draw_bezier_cubic`, `draw_bezier_quadratic`, `draw_text`, `draw_text_centered`, `push_clip_rect`, `pop_clip_rect`, `measure_text` (цвета — `r,g,b,a` 0..1; полный список — в README).

Управление персонажем из SCM: `set_player_control(playerChar, 0/1)`. Синтетический ввод (эмуляция нажатий/кликов) в API не входит.

### Память, сигнатуры и хуки

Базовые функции работают через `ReadProcessMemory`/`WriteProcessMemory` и `SAFE_PATCH`:

- `memory.read(address, size)`, `memory.write(address, value, size, [unprotect])` (size 1..8), `memory.valid(address, [size])`;
- `memory.getint8/16/32/64` / `setint8/16/32/64`, `getpointer/setpointer` (8 байт), `getfloat/setfloat`, `getdouble/setdouble`;
- `memory.readString(address, [maxLen])`, `memory.writeString(address, text, [nullTerminate])`, `readBytes(address, size)`, `writeBytes(address, data, [unprotect])`.

Адреса можно передавать числом или `ffi.cast("uintptr_t", ...)` (cdata приводится через `tonumber`); указатели 48-битные, точно представимы в Lua `number`.

```lua
local base = memory.base()                 -- база gta_vcs.exe
local mbase, msize = memory.module(nil)    -- база и размер главного модуля
local start, size = memory.module("user32.dll")

-- Поиск сигнатуры (?? — wildcard); без start/end сканируется главный модуль
local addr = memory.find("48 8B 05 ?? ?? ?? ??", base, base + 0x100000)
local hits = memory.scan("48 8B 05 ?? ?? ?? ??", base, base + msize, 16)
```

- Шаблоны `memory.find`/`memory.scan` поддерживают `??`/`?`/`*` (любой байт) и полубайтовые маски `4?` / `?4` (например, `48 4?` — байт `0x40..0x4F`); пробелы и запятые между байтами необязательны.
- Адресные аргументы `memory.*` принимают число, `uint64_t`-cdata и указательные cdata (`ffi.cast("void*", addr)`).
- `memory.protect(address, size, protection) -> ok, oldProtect`: строка `"rwx"`, `"rw"`, `"rx"`, `"r"`, `"x"`, `"noaccess"` или числовой `PAGE_*`;
- `memory.alloc(size) -> address` (VirtualAlloc RWX) и `memory.free(address)`;
- `memory.call(address, a1..a6) -> result` — вызывает функцию с целочисленными/указательными аргументами (до 6, Windows x64 integer ABI), возвращает `rax` числом; для float/double-аргументов и структур используйте FFI;
- `char.getPointer(handle)` и `player.getPointer()` дают нативные указатели для чтения полей через `memory`/FFI (смещения — в `game.offsets`).

Хуки (MinHook, до 64 одновременно, снимаются автоматически при выгрузке/перезагрузке скрипта):

```lua
local id, err = memory.hook(address, function(original, a, b, c, d, e, f)
    -- a..f — до 6 целочисленных/указательных аргументов
    -- local r = original(a, b, c, d, e, f)  -- вызвать оригинал вручную
    -- return r                              -- подменить/вернуть результат
    -- return nil                            -- ничего не вернули: оригинал вызовется сам
    return original(a, b, c, d, e, f)
end)
print(memory.hookStats(id).calls)
memory.unhook(id) -- или memory.unhookAll()
```

- `memory.unhook(id)`, `memory.unhookAll()`, `memory.callOriginal(id, ...)`, `memory.hookEnabled(id, bool)`, `memory.hookStats(id)` → `{calls, skipped, errors, enabled, active, target}`.
- Коллбэк синхронный, выполняется в потоке, вызвавшем функцию; аргументы и возврат — целые/указатели (до 6, x64 integer ABI). **Не вызывайте в коллбэке SCM-команды и игровое API** (только `memory`, FFI, `print`) — иначе возможен таймаут/дедлок. Коллбэк запускается только если Lua-лок свободен; если занят (например, скрипт ждёт SCM), хук пропускает коллбэк и вызывает оригинал (`skipped` в статистике). Не ставьте хуки на горячие функции без необходимости и не делайте в них тяжёлых операций.
- При исключении в коллбэке `SAFE_PATCH` логирует ошибку и вызывает оригинал; при ошибке Lua счётчик `errors` растёт.
- Не путайте `memory.hook` с событиями игры: `onPedKilled`, `onVehicleDestroyed`, `onPlayerWasted` и другие реализованы отдельно в `GameEvents`.


### Безопасность скриптов

Сообщения `print()` скриптов и предупреждения/ошибки безопасности выводятся и в `moonloader.log`, и в F1-консоль.

Настраивается файлом `<game>/scripts/moonloader_security.ini` (ключ=значение, `#` — комментарий):

- `mode=standard|sandbox` — в `sandbox` неподписанные скрипты (кроме `trusted=...)` запускаются в песочнице: отключаются `ffi`, `os.execute`, `io.popen`, сетевые модули (`socket`, `ssl`, `mime`, `http`), `package.loadlib`; от `memory` остаётся только чтение (`base/module/valid/read/readBytes/readString/get*/scan/find`); `io.open/io.lines/io.input/io.output/dofile/loadfile/os.remove/os.rename` ограничены папкой `scripts/` и путями из `allow_paths=...`.
- `warn_unsigned=1|0` — предупреждать в логе и F1-консоли о неподписанных скриптах и скриптах, использующих опасные API (`ffi`, `memory.write/alloc/protect/call/hook`, `os.execute`, `io.popen`, сеть и т.п.).
- Онлайн-инструмент подписи: [Sign tool]({{ '/tools/sign.html' | relative_url }}). `rsa_modulus=<hex>`, `rsa_exponent=<hex>` — основной публичный RSA-ключ (PKCS#1 v1.5 + SHA-256). Подпись скрипта — base64 в файле `<script>.lua.sig` (или `.luac.sig`); подписанные скрипты считаются доверенными и не ограничиваются песочницей.
- `trusted_keys=keys/alice.pub,keys/bob.pub` — дополнительные публичные ключи авторов (пути относительно `scripts/` или абсолютные). Каждый файл — `rsa_modulus=...`/`rsa_exponent=...` или PEM `-----BEGIN PUBLIC KEY-----`. Дополнительно автоматически подхватываются все `scripts/keys/*.pub`. Подпись скрипта проверяется по всем доверенным ключам: достаточно совпадения с любым из них.
- `trusted=autoload.lua,foo.lua` — имена скриптов, которым разрешён полный доступ в sandbox-режиме.
- `ai_bridge_token=<token>` (или env `MOONLOADER_AI_TOKEN`) — включает авторизацию AI Bridge: запросы без `Authorization: Bearer <token>`, `X-Auth-Token: <token>` или `?token=<token>` получают `401`.
- `allow_paths=C:\Games\GTAVCS20\logs;...` — дополнительные разрешённые префиксы путей (через `;`/`,`).

## AI Bridge (HTTP API)

Для ИИ-разработки во время работы игры MoonLoader поднимает локальный HTTP API (по умолчанию выключен; включите в F1 → Live Edit → Start live edit или задайте `MOONLOADER_AI_AUTOSTART=1`) на **`http://127.0.0.1:38765/`** (переопределяется через `MOONLOADER_AI_PORT`). Сервер слушает только loopback и не имеет аутентификации — не открывайте его во внешнюю сеть.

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

Микрофон + динамик образуют полный голосовой цикл для подключённого ИИ: WAV с микрофона → STT → ответ LLM → TTS WAV → `POST /api/audio/play`. Готовая реализация цикла (Whisper.cpp + OpenCode-агент + Piper/edge-tts) лежит в [`assistant/`](https://github.com/0xcds4r/gtavcs20-moonloader/tree/main/assistant).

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

```text
src/
  common.h                     сигнатуры, оффсеты и vtable-слоты бинарника игры
  main.cpp                     экспорт DLL (VCSPLUGIN_Init)
  MoonLoaderPlugin.{hpp,cpp}   композиция и жизненный цикл плагина
  core/                        Logger, GamePaths, FileSystem, SafePatch, NativeHook (MinHook)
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
- **MinHook** — BSD 2-Clause, `third_party/minhook` (хуки функций для `memory.hook`).
- **LuaSocket 3.1** — MIT, `third_party/luasocket` (сеть: TCP/UDP/HTTP/FTP/SMTP, mime, ltn12).
- **Lua CJSON 2.1** — MIT, `third_party/lua-cjson` (JSON).
- **LPeg 1.0.2** — MIT, `third_party/lpeg` (PEG-парсеры).
- **LuaFileSystem 1.9** — MIT, `third_party/luafilesystem` (файловая система).
- **LuaSec 1.3.2** — MIT, `third_party/luasec` (TLS/HTTPS).
- **OpenSSL 3.0.16** — Apache-2.0, `third_party/openssl` (статически слинкован).
- Заголовки загрузчика — `include/` (submodule `gtavcs20-plugin-loader`, ветка `include`).
