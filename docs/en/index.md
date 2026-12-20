---
title: VCS20 MoonLoader — English
---


# GTA Vice City Stories 20th Anniversary Edition — MoonLoader

A MoonLoader-style Lua scripting plugin for **GTA Vice City Stories 20th Anniversary Edition** (PC, x64). It lets you write LuaJIT 2.1 scripts with access to the game's SCM commands, memory, an ImGui overlay and a built-in console with a code editor.

The plugin runs on top of [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader) (API v3).

## Voice AI assistant

The [`assistant/`](https://github.com/0xcds4r/gtavcs20-moonloader/tree/main/assistant) directory contains a ready-to-deploy voice/text assistant for the AI Bridge (Whisper.cpp + OpenCode agent + Piper/edge-tts): it creates game scripts and scenarios by voice or text, checks logs/screenshots, supports barge-in and voice corrections. Quick start: `bash assistant/setup.sh && bash assistant/run.sh` (details in `assistant/README.md`, Russian).

## Features

- **LuaJIT 2.1**: JIT, `ffi`, `jit`, `bit`, Lua 5.2 compatibility.
- **Isolated scripts**: each script has its own `lua_State`; scripts load recursively from `<game>/scripts/` (`*.lua`, `*.luac`).
- **Coroutines**: `main()` and `lua_thread` support `wait(ms)`, `wait(0)` (one frame), `wait(-1)` (park until resumed).
- **All 1314 VCS SCM commands**: available globally and in the `scm` table, including variadic `start_new_script`, `call`, `call_not`; metadata, search, describe and dynamic invoke (`scm.find/describe/invoke`).
- **Game state**: `game.getState()`, `game.state`, `game.isGameLoaded()`, `game.isMenuActive()`, `game.skipIntro()`; `isPlayerPlaying()` reflects actual game loading, not just a non-null player ped.
- **Game API**: player, characters, cars, money, health, coordinates, conditions, wanted level, weapons, blips, time of day; `char.getPointer(handle)` and `game.offsets` for native memory. Coordinates and entity parameters use SCM commands when possible, with direct memory access as a fallback.
- **Input**: `isKeyDown/isKeyPressed/isKeyReleased/isKeyUp`, `isMouseButtonDown/isMouseButtonPressed/isMouseButtonReleased`, `getMousePos/setMousePos`, `setCursorVisible/isCursorVisible` and the `input` table (`keyState`/`mouseButtonState`); input is sampled once per Lua tick and shared by all scripts.
- **ImGui 1.92**: windows, buttons, sliders, tabs, text inputs, `imgui.on_draw(fn)`. Rendered in D3D9 `EndScene`.
- **Built-in console (F1)**: log, script manager and a Lua editor with syntax highlighting, autocomplete, find/replace, go-to-line and draft autosave.
- **Configs and events**: `inicfg`, `addEventHandler`, `removeEventHandler`, script metadata. `require()` resolves modules from `<game>/scripts/`.
- **Logging**: `<game>/scripts/moonloader.log`.
- **AI Bridge (disabled by default; enable via F1 → Live Edit → Start live edit or `MOONLOADER_AI_AUTOSTART=1`)**: local HTTP API on `http://127.0.0.1:38765/` for AI agents — write/read/load/reload/unload scripts, execute console/Lua, read logs and capture PNG screenshots.
- **SAFE_PATCH crash guard**: native exceptions (access violations, illegal instructions, division by zero) caused by Lua scripts, bad memory access, ImGui callbacks or invalid SCM calls are caught and logged instead of crashing the game. The affected script is paused when possible.

## Installation

1. [Install the plugin loader](https://github.com/0xcds4r/gtavcs20-plugin-loader/releases/latest) into the game directory.
2. Copy `moonloader.dll` into `<game>/plugins/`.
3. Put scripts into `<game>/scripts/` (subdirectories are supported).
4. Launch the game and check `<game>/scripts/moonloader.log`.

Building from source:

```sh
git clone --recursive https://github.com/0xcds4r/gtavcs20-moonloader.git
cd gtavcs20-moonloader
make -j8
make install GAME_DIR=/path/to/GTAVCS20
```

Requirements: `x86_64-w64-mingw32-g++`, `x86_64-w64-mingw32-gcc`, GNU `make`.

## First script

```lua
script_name("My Script")
script_author("Me")
script_version("1.0")
script_description("Example VCS MoonLoader script")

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

The example lives in `examples/example.lua`: empty handlers for every event (`onScriptLoad`, `onScriptTerminate`, `onScriptReload`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onWindowMessage`, `onLoadGame`, `onStartNewGame`, `onSaveGame`, `onPlayerWasted`, `onPlayerRespawn`, `onWeaponFired`, `onMissionPassed`, `onPedKilled`, `onVehicleDestroyed`, `onVoiceCommand`) with no logic, plus a LuaJIT FFI example in `main()`. It is also copied into `scripts/` of the release ZIP and installed by `install.ps1`/`install.cmd`.

## Script structure

### Metadata

`script_name`, `script_author`, `script_authors`, `script_version`, `script_version_number`, `script_description`, `script_dependencies`, `script_moonloader`, `script_url`, `script_properties`.

### Events

`onScriptLoad`, `onScriptTerminate`, `onScriptReload(script)`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onWindowMessage(msg, wparam, lparam)` (game WndProc messages delivered to the worker thread; queue capped at 256), plus lifecycle events `onLoadGame()`, `onStartNewGame()` and `onSaveGame(slot)` (0-based slot), plus gameplay events `onPlayerWasted()`, `onPlayerRespawn()`, `onWeaponFired(weapon, ammo)`, `onMissionPassed()`, `onPedKilled(handle)`, `onVehicleDestroyed(handle)`, `onVoiceCommand()`. The full handler list with signatures is in `examples/example.lua`. `addEventHandler(name, fn)` and `removeEventHandler(name, fn)` (returns the number of removed handlers) are also available; handlers may be registered from `main()`, event callbacks and `lua_thread`. Lifecycle events are delivered to the Lua worker thread when a save is loaded (`GenericLoad`), a new game starts, or a save completes (`SaveSlot`).

```lua
function onScriptMessage(message, script)
    print("message:", message)
end
```

Do not use `wait()` inside `onExitScript` or `onQuitGame` — the script state is being torn down. `wait()` is allowed in `main()` and the other events.

### Threads

```lua
local th = lua_thread.create(function(a, b)
    while true do
        wait(500)
        print("thread", a, b)
    end
end, 1, 2)
```

A thread object exposes `status()` (`"running"`, `"paused"`, `"dead"`), `terminate()` and `resume()` (unparks a thread waiting on `wait(-1)` on the next tick); after the thread finishes or is removed the handle stays safe (`status()` returns `"dead"`).

## Game API

Available globally and through the `game`, `player`, `char` and `car` tables.

### Player

| Function | Description |
| --- | --- |
| `isPlayerPlaying()` | Game is in `PLAYING_GAME` and the player ped is available (false in menus and while loading) |
| `getPlayerPos()`, `getPlayerCoordinates()` | `x, y, z` or `nil`. Prefers SCM `get_char_coordinates` |
| `setPlayerPos(x, y, z)`, `setPlayerCoordinates(x, y, z)` | Teleport; prefers SCM `set_char_coordinates` |
| `getPlayerPed()`, `getPlayerPointer()` | Native ped pointer |
| `getPlayerChar()`, `getPlayerHandle()` | SCM handle of the player (`nil` if unavailable) |
| `getPlayerHealth()`, `setPlayerHealth(v)` | Health |
| `getPlayerArmour()` | Armour |
| `getPlayerHeading()`, `setPlayerHeading(v)` | Heading |
| `getPlayerCar()` | Vehicle handle or `nil` (returns `nil` when on foot) |
| `isPlayerOnFoot()` | Player is on foot |
| `isPlayerInAnyCar()` | Player is in a vehicle |
| `isPlayerInCar(car)` / `player.isInCar(car)` | Player is in the specified vehicle (`is_char_in_car`) |
| `isPlayerDead()`, `isPlayerAlive()` | State checks |
| `getPlayerMoney()`, `setPlayerMoney(v)`, `addPlayerMoney(v)` | Money |
| `player.setFrozen(bool)` / `freezePlayer(bool)` | Freeze/unfreeze player position (`freeze_char_position`) |
| `player.setFastReload(bool)` / `setPlayerFastReload(bool)` | Fast reload |
| `player.setInfiniteSprint(bool)` / `setPlayerNeverTired(bool)` | Infinite sprint stamina |
| `player.setControlEnabled(bool)` | Enable/disable player control |
| `player.addArmour(n)` / `addArmor(n)` | Add armour |
| `player.getWantedLevel()`, `setWantedLevel(n)`, `clearWantedLevel()`, `setMaxWantedLevel(n)` | Wanted level (`store_wanted_level` / `alter_wanted_level` / `clear_wanted_level`); global aliases `getPlayerWantedLevel/setPlayerWantedLevel/clearPlayerWantedLevel` also exist; `player.isWantedLevelGreater(n)` / `isPlayerWantedLevelGreater(n)` wraps `is_wanted_level_greater` |
| `game.setMaxWantedLevel(n)` | Maximum wanted level |
| `player.giveWeapon(id, [ammo])`, `removeWeapons()`, `setCurrentWeapon(id)` | Player weapons |
| `player.increaseMaxHealth(n)`, `increaseMaxArmour(n)` | Increase max health/armour |
| `player.getCurrentWeapon()`, `getAmmoInWeapon(id)`, `hasWeapon(id)` | Current weapon, ammo and weapon ownership |

### Characters (`char`)

`getCharPos(h)` / `setCharPos(h, x, y, z)`, `getCharCoordinates` / `setCharCoordinates`, `getCharHealth(h)` / `setCharHealth(h, v)`, `getCharArmour(h)`, `getCharHeading(h)` / `setCharHeading(h, v)`, `getCharCar(h)`, `isCharOnFoot(h)`, `isCharInAnyCar(h)`, `isCharDead(h)`, `isCharStillAlive(h)`, `getCharPointer(h)` → native `CPed*` pointer (or `nil` if the handle is invalid). Also: `char.exists(h)`, `char.delete(h)`, `char.setAccuracy(h, n)`, `char.killOnFoot(h, target)`, `char.setForcedThreat(h, target)`, `char.addArmour(h, n)`, `char.setMaxHealth(h, n)`, `char.giveWeapon(h, id, [ammo])`, `char.removeWeapons(h)`, `char.setFrozen(h, bool)`, `char.getCurrentWeapon(h)`, `char.getAmmoInWeapon(h, id)`, `char.hasWeapon(h, id)`, `char.isOnScreen(h)`, `char.isShooting(h)`, `char.isStopped(h)`, `char.isInControl(h)`, `char.isInWater(h)`, `char.isDrowning(h)`, `char.isOnFire(h)`, `char.isDucking(h)`, `char.isInCar(h, car)`, `char.isInModel(h, model)`, `char.isModel(h, model)`.

### Cars (`car`)

`getCarPos(h)` / `setCarPos(h, x, y, z)`, `getCarCoordinates` / `setCarCoordinates`, `getCarHealth(h)` / `setCarHealth(h, v)`, `getCarHeading(h)` / `setCarHeading(h, v)`, `getCarModel(h)`, `getCarSpeed(h)`, `deleteCar(h)`, `markCarAsNoLongerNeeded(h)`. Also: `car.exists(h)`, `car.delete(h)`, `car.getColours(h)` → `primary, secondary`, `car.setColours(h, primary, [secondary])` / `setColor`, `car.isModel(h, model)`, `car.getMaxHealth(h)` / `car.setMaxHealth(h, v)`, conditions `car.isOnScreen/isDead/isOnFire/isUpsidedown/isStuck/isVisiblyDamaged/isInWater/isStopped/isInAir(h)`, `car.getDriver(h)`, `car.getPassenger(h, seat)`, `car.getPassengerCount(h)`, `car.getMaxPassengerCount(h)` (empty seats/driver → `nil`).

### Spawning vehicles and characters

- `game.loadModel(model, [timeoutMs=3000])` — request a model and wait for `has_model_loaded` (up to the timeout).
- `car.create(model, x, y, z, [heading=0], [timeoutMs=3000])` / `car.spawn(...)` / `spawnCar(...)` → handle or `nil, err`; loads the model, calls `create_car` and optionally `set_car_heading`.
- `char.create(model, x, y, z, [pedType=4], [heading=0], [timeoutMs=3000])` / `char.spawn(...)` / `spawnChar(...)` → handle or `nil, err`; loads the model, calls `create_char` (`pedType, model, x, y, z`) and optionally `set_char_heading`.
- Example: `local car = car.create(270, x, y, z, 90.0)` (270 is Infernus), `local ped = char.create(14, x, y, z, 4, 180.0)`.

`player`, `char` and `car` tables also provide short method aliases: `getPos/setPos/getCoordinates/setCoordinates`, `getHealth/setHealth`, `getArmour`, `getHeading/setHeading`, `getCar`, `getPointer`; `car` additionally has `getModel`, `getSpeed`, `getHeading/setHeading`; `player` has `isPlaying`, `getMoney/setMoney/addMoney`.

### Objects (`object`)

`object.create(model, x, y, z, [timeout])` / `createObject(...)`, `object.createNoOffset(model, x, y, z)`, `createObjectNoOffset(...)` → handle or `nil`; `object.exists(h)`, `object.delete(h)`, `object.getPos(h)` / `getCoordinates(h)`, `object.setPos(h, x, y, z)`, `object.getHeading(h)`, `object.setHeading(h, deg)`, `object.setVelocity(h, vx, vy, vz)`, `object.addVelocity(h, vx, vy, vz)`, `object.setCollision(h, bool)`, `object.setDynamic(h, bool)`, `object.setDrawLast(h, bool)`, `object.markAsNoLongerNeeded(h)`, `object.dontRemove(h)`, `object.isOnScreen(h)`, `object.getHealth(h)` / `object.setHealth(h, v)`, `object.isInWater(h)`, `object.isAlive(h)`. Global aliases: `createObject`, `createObjectNoOffset`, `deleteObject`, `doesObjectExist`, `getObjectPos`, `setObjectPos`, `getObjectHeading`, `setObjectHeading`.

### Pickups (`pickup`)

Performance: `game.getPerformanceStats()` returns counters `tickCount/tickAvgMs/tickMaxMs`, `gameplayPollCount/gameplayPollAvgMs/gameplayPollMaxMs`, `scmInvokeCount/scmInvokeAvgMs/scmInvokeMaxMs`, plus `trackedPeds/trackedVehicles/trackedObjects/scriptCount`; `game.resetPerformanceStats()` resets the counters. Gameplay events read ped/vehicle health directly from memory (no per-entity SCM calls), so polling cost does not grow with the number of tracked entities.

Pools and OOP wrappers: `game.getPeds/getVehicles/getObjects([limit])` → entity handles from the native CPed/CVehicle/CObject pools, `game.getNearbyPeds/getNearbyVehicles/getNearbyObjects(x, y, z, radius, [limit])` → nearest sorted by distance; `game.getTrackedPeds/getTrackedVehicles/getTrackedObjects` — tracked entities (`char.create`/`car.create`/`object.create` register automatically; used for `onPedKilled`/`onVehicleDestroyed`). Wrappers: `char.wrap(handle)` → `Ped` object (`:getPos/setPos`, `:getHealth/setHealth`, `:getArmour`, `:getHeading/setHeading`, `:getCar`, `:isDead/:isAlive`, `:exists/:isValid/:delete`, `:setFrozen`, weapons, `:getPointer`), `car.wrap(handle)` → `Vehicle` (`:getPos/setPos`, `:getHealth/setHealth`, `:getMaxHealth/setMaxHealth`, `:getHeading/setHeading`, `:getModel`, `:getSpeed`, `:getColours/setColours`, `:getDriver/:getPassenger`, conditions, `:delete`), `object.wrap(handle)` → `Object`; `player.getPed()` and `player.getVehicle()` return wrappers; all have `:getHandle()`.

`pickup.create(model, pickupType, x, y, z, [timeout])` → handle or `nil, err`; `pickup.createMoney(x, y, z, cash)`; `pickup.createWithAmmo(model, pickupType, ammo, x, y, z, [timeout])` → handle or `nil, err`; `pickup.hasBeenCollected(h)`; `pickup.remove(h)`; `pickup.addBlip(h)` → blip handle or `nil`.

### Missions, audio and interiors

- **`mission`**: `canPlayerStart(handle)` (condition), `isMissionScript()`, `registerGiven()`, `registerPassed(gxtKey)`, `registerOddjobPassed()`, `setTotalMissions(n)`, `playPassedTune(soundId)`, `loadText(tableName)`, `restartCritical(x, y, z, [heading])`.
- **`audio`**: `playAt(x, y, z, soundId)`, `playContinuous(x, y, z, soundId)` → handle or `nil`, `stop(handle)`, `getRadioChannel()`, `setRadioChannel(channel, [startFromMs])`, `playPoliceRadio(x, y, z)`, `hasMissionAudioLoaded(slot)`, `hasMissionAudioFinished(slot)`, `getFreeMissionAudioSlot()`, `getMissionAudioBusyCount()`, `loadMissionAudio(slot, name)`, `playMissionAudio(slot, enable)`, `setMissionAudioPosition(slot, x, y, z)`, `clearMissionAudio(slot)`, `getMissionAudioDuration(slot)`.
- **`interior`**: `getRadius(id)` → number or `nil`, `getPosition(id)` → `x, y, z` or `nil`.

### Misc

`getGameTimer()`, `getGroundZ(x, y, z)`, `game.requestModel(id)`, `game.isModelLoaded(id)`, `game.markModelAsNoLongerNeeded(id)` / `releaseModel(id)`, `game.clearArea(x, y, z, radius, [flags])`, `game.setTimeOfDay(hour, minute)`, `game.getTimeOfDay()` / `getTimeOfDay()` → `hour, minute`, `game.forceWeather(id)`, `game.releaseWeather()`, `game.forceWeatherNow(id)`, `game.addExplosion(x, y, z, type)`, `game.playSoundAt(x, y, z, id)`, `game.isPointOnScreen(x, y, z, [radius])`, `game.getState()`, `game.isGameLoaded()` / `game.isLoaded()`, `game.isMenuActive()`, `game.skipIntro()`.

`game.state`: `STARTUP=0`, `INIT_LOGO_MPEG=1`, `LOGO_MPEG=2`, `INIT_INTRO_MPEG=3`, `INTRO_MPEG=4`, `INIT_ONCE=5`, `INIT_FRONTEND=6`, `FRONTEND=7`, `INIT_PLAYING_GAME=8`, `PLAYING_GAME=9`. `game.isGameLoaded()` means state `PLAYING_GAME`, `m_bGameNotLoaded == false` and the player is available. When `scripts/autoload.lua` exists, the plugin sets `gbNoMovies` before full initialization; `game.skipIntro()` also sets only `gbNoMovies`, so the startup state machine jumps straight to `INIT_ONCE` without starting logo/intro movies (call it as early as possible, e.g. from `main()`). The movie-wait skip flag is intentionally left untouched; setting it while a movie is already playing can leave the video overlay flickering on top of loading/gameplay.

### Loading a save from a script

- `game.loadSave(slot) -> bool` — queue loading a slot (0 = `GTAVCSsf1.b`); the request is executed on the game thread in the main menu (via an `rsFRONTENDIDLE` hook) using the same sequence as the Load Game menu action: slot validation, `DoSettingsBeforeStartingAGame`, `m_bWantToRestart`, `m_bWantToLoad`. If called during startup/gameplay, it stays pending until the main menu appears. A second request before completion returns `false`.
- `game.getLoadStatus() -> "idle" | "pending" | "scheduled" | "no_valid_save" | "failed"`; after a successful load (`onLoadGame`) it returns to `idle`.
- `game.cancelLoadSave()` — cancel a pending request.
- `game.saveGame(slot) -> bool` — queue saving to slot `0..7`; the write runs on the game thread (`SaveSlot`/`GenericSave`) and dispatches `onSaveGame(slot)` on success. A second request before completion returns `false`.
- `game.getSaveStatus() -> "idle" | "pending" | "saved" | "failed"`, `game.cancelSaveGame()` — cancel a pending save.
- `game.trackPed(handle)` / `game.untrackPed(handle)`, `game.trackVehicle(handle)` / `game.untrackVehicle(handle)` — add entities to explicit tracking (entities from `char.create`/`car.create` are tracked automatically). `onPedKilled`/`onVehicleDestroyed` cover all peds/vehicles from native pools by default; disable with `game.setGlobalEntityEvents(false)` and query with `game.getGlobalEntityEvents()`.
- `game.getSaveDirectory() -> string`, `game.isSaveSlotValid(slot) -> bool`, `game.getSaveSlotInfo(slot) -> table` (`slot`, `path`, `exists`, `valid`, `size`, `modified`), `game.deleteSaveSlot(slot) -> bool` — inspect/delete save files `GTAVCSsf1.b..GTAVCSsf8.b` in `Documents\GTA Vice City Stories User Files`.

Auto-load example (skip intro movies and load slot 0):

```lua
function main()
    game.skipIntro()
    game.loadSave(0)
end
```

### HUD and blips

- `hud.setVisible(bool)`, `hud.setRadarVisible(bool)`;
- `blip.addForCar(car)`, `blip.addForCoord(x, y, z)`, `blip.addForChar(h)`, `blip.addForObject(h)`, `blip.addSpriteForCoord(x, y, z, icon)` → blip handle or `nil` (also globals `addBlipForCar`, `addBlipForCoord`);
- `blip.setColor(blip, color)`, `blip.setScale(blip, scale)`, `blip.setDimmed(blip, bool)`, `blip.setDisplay(blip, mode)`, `blip.remove(blip)`, `blip.clearAll()` (also `removeBlip`, `clearAllRadarBlips`).

### Camera

- `camera.set_free(x, y, z, yawDeg, pitchDeg[, rollDeg])` / `camera.set_pose(...)` — set the game fixed camera; both SCM commands (`set_fixed_camera_position` + `point_camera_at_point` with `JUMP_CUT`) are sent in a single game script tick;
- `camera.disable_free()` / `camera.restore()` — restore the normal camera;
- `camera.is_free()` — whether free camera is active;
- all camera functions return `ok, err` without throwing.

`setGameInputBlocked(bool)` blocks the game's DirectInput input without showing an ImGui cursor; `isWindowFocused()` reports whether this game window owns focus (Lua key/mouse helpers already ignore unfocused windows).

The `game.offsets` table exposes known VCS field offsets for native memory: `positionX/Y/Z` (`0x38/0x3C/0x40`), `pedInVehicleFlag` (`0x4E0`), `pedVehiclePointer` (`0x4D8`), `poolEntityStride` (`0x970`).

> Condition functions return a `boolean`. `getPlayerChar()`/`getPlayerHandle()` return an SCM handle that can be passed to `getCharPos`, `isCharOnFoot` and other character SCM commands/API functions.

## SCM commands

**[Searchable reference for all 1314 SCM commands →](../scm/)**

All 1314 VCS commands are available in two ways:

```lua
-- globally
local x, y, z = get_char_coordinates(getPlayerChar())

-- through the scm table
local timer = scm.get_game_timer()
local health = scm.get_char_health(getPlayerChar())
```

If a command name collides with a Lua/core function (for example `print`, `wait`), use `scm.print`, `scm.wait`.

Condition commands return an extra `boolean`:

```lua
local onFoot = is_char_on_foot(getPlayerChar())
local inCar = is_char_in_any_car(getPlayerChar())
```

### Variadic commands

```lua
start_new_script(label, arg1, arg2, ...)
call(argsCount, outCount, localsBaseIndex, label, arg1, arg2, ...)
call_not(argsCount, outCount, localsBaseIndex, label, arg1, arg2, ...)
```

`argsCount` must equal the number of trailing arguments. Use `scm.int(v)` and `scm.float(v)` to force a numeric type; booleans are encoded as 0/1 and strings as SCM strings.

`scm.script_space()` returns `baseAddress, size` of the script space while the SCM runtime is available (`nil` in the main menu).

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

Main functions: `imgui.on_draw(fn)`, `imgui.clear_draw()`, `imgui.is_ready()`, windows/child windows, text, buttons, checkboxes, sliders, drags, inputs, combos, progress bars, trees, tabs, groups, window layout helpers (`get_window_pos/size`, `get_content_region_avail`, `get_cursor_pos/set_cursor_pos`, `dummy`, `is_item_active`, `is_window_collapsed`; submit an item such as `imgui.dummy(1, 1)` after `set_cursor_pos`) and `imgui.get_io()`. Constants live in `imgui.window_flags` and `imgui.cond`.

ImGui functions (except `on_draw`, `clear_draw`, `is_ready`) may only be called inside `on_draw`. The callback runs on the render thread; do not call `wait()` inside it. Do not call game API/SCM functions (`getPlayerPos`, `getPlayerHealth`, SCM commands) inside `on_draw` either: poll them in `main()`/`lua_thread` with `wait()` and draw cached values.

Rendering happens in D3D9 `EndScene`. If the Lua worker thread is busy executing a script at that moment, the plugin replays the last ImGui frame, so the overlay does not flicker or disappear.

## Built-in console (F1)

Press **F1** in the main menu or in-game. Text inputs support Unicode/Cyrillic (including Russian keyboard layouts under Wine). While the console is open, mouse and keyboard input is captured; the game's DirectInput and cursor clipping/recentering are neutralized so the cursor moves freely. Closing the console returns input to the game.

Tabs:

- **Console** — colored log with All/Info/Warnings/Errors filters, copy, clear, command history and Tab completion.
- **Scripts** — loaded scripts table (ID, name, status, file) with Pause / Resume / Reload / Unload / Edit / Delete, a recursive script file list with filter, Load/Reload/Delete buttons, New Script and Reload all.
- **Editor** — built-in Lua editor with file tabs, line numbers, syntax highlighting, current/error line highlighting, indent guides, bracket and `end` matching, draft recovery and a monospace font.
  - **Shortcuts**: Ctrl+S — save, Ctrl+Enter — save & reload script, Ctrl+F — find, Ctrl+H — replace, Ctrl+G — go to line, Ctrl+/ — toggle comment, Ctrl+Z / Ctrl+Y — undo/redo, Ctrl+Space — autocomplete, Ctrl+wheel — zoom.
  - Closing with unsaved changes asks whether to save, discard or cancel.
- **Live Edit** — AI Bridge controls: start / stop / restart the local HTTP server, copy its URL, view running state, port, request count and recent AI requests. At the top there is a **Write to AI by text...** input + **Send** button (messages go to the connected AI via `POST /api/assistant/text` and appear in the log as `[Text] ...`). Includes a **Listen microphone (live)** checkbox with 16 kHz mono capture and level meter; fetch audio with `GET /api/mic/latest.wav?seconds=10` and deliver transcripts with `POST /api/voice` to Lua `onVoiceCommand(text)` handlers.

### Console commands

- **General**: `help` (`?`), `commands [filter]`, `clear` (`cls`), `echo <text...>`, `close`, `version`, `status`, `tab <console|scripts|editor|live>`, `fps`
- **Scripts**: `script` (`scripts`) with `list`, `info`, `load`, `reload`, `unload`, `pause`, `resume`, `edit`, `files`, `new`, `dir`, `save`, `delete`; plus top-level `reload`, `unload`, `pause`, `resume`
- **Editor**: `edit [file|name]`, `cat <file>`
- **Debug**: `player`, `mem` (`memory`) with `read`/`write`/`i8`/`i16`/`i32`/`u32`/`f32`/`f64`, `scm`, `lua <code>`, `log` (`tail [n]`, `path`, `clear`)

### Console API from Lua

```lua
console.open()
console.close()
console.is_open()
console.clear()
console.print("text")
local ok, output = console.exec("player")
```

## Other libraries

- **`script`**: `script.load(file)`, `script.find(name)`, `script.list()`, `script.get(id)`, `script.this`; script objects expose properties and `pause`, `resume`, `unload`, `reload`, `isValid` methods. Metadata properties: `name`, `author`, `authors`, `version`, `versionNumber`, `description`, `url`, `moonloaderVersion`, `dependencies`, `properties`, `path`, `filename`, `id`, `status`. A dead script handle stays safe: `status == "dead"`, `isValid() == false`, `id` is available and methods are no-ops.
- **`inicfg`**: `inicfg.load([defaultTable], [file])`, `inicfg.save(table, [file])`. Files live in `scripts/config/`.
- **ImGui menus with free cursor**: `imgui.set_input_capture(true/false)` toggles mouse/keyboard capture and cursor for custom menus; cleared when the script unloads.
- **Utilities**: `print(...)`, `wait(ms)`, `thisScript()`, `reloadScripts()`, `addEventHandler(event, fn)`, `removeEventHandler(event, fn)`, `getTickCount()`.
- **Modules**: `package.path` already contains `<game>/scripts/?.lua` and `<game>/scripts/?/init.lua`, so `require("mymodule")` finds `scripts/mymodule.lua`.
- **LuaJIT**: `require("ffi")`, `jit`, `bit` are available out of the box — FFI can work with arbitrary structures and call Win32/game functions by address.
- **Shared state**: `shared` (`shared.set/get/remove/clear/keys`, also `require("shared")`) — scalar values (number/string/boolean) shared by all scripts and surviving a single script reload.
- **Bundled Lua libraries** (registered in `package.preload` for every script, available via regular `require`):
  - **LuaSocket 3.1** (`socket`): `socket.tcp`, `socket.udp`, `socket.connect`, `socket.bind`, `socket.select`, `socket.dns`, `socket.gettime`; modules `socket.http` (`http.request`), `socket.url`, `socket.headers`, `socket.ftp`, `socket.smtp`, `socket.tp`, `ltn12`, `mime` (base64/quoted-printable);
  - **Lua CJSON 2.1** (`cjson`, `cjson.safe`): `cjson.encode(value)`, `cjson.decode(str)`;
  - **LPeg 1.0.2** (`lpeg`): `lpeg.match(pattern, subject)`, `lpeg.P/R/S/C/Ct/Cc/V/Grammar`;
  - **LuaFileSystem 1.9** (`lfs`): `lfs.currentdir`, `lfs.chdir`, `lfs.attributes`, `lfs.symlinkattributes`, `lfs.mkdir`, `lfs.rmdir`, `lfs.dir`, `lfs.touch`, `lfs.lock_dir`;
  - **LuaSec 1.3.2 + OpenSSL 3.0.16** (`ssl`, `ssl.https`, `ssl.core`, `ssl.context`, `ssl.x509`, `ssl.config`): TLS/HTTPS, `https.request(url)`.
- **Lua 5.2 compat**: `goto`, `__len` and some 5.2 standard functions.
`ssl.https` defaults to `verify = "none"`; use `ssl.wrap`/`ssl.newcontext` with `verify = "peer"` and `cafile` for certificate verification (no CA bundle is bundled). HTTPS example: `local body, code = require("ssl.https").request("https://example.com/")`.

Network/JSON example:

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

### Input and cursor

| Function | Description |
| --- | --- |
| `isKeyDown(vk)` / `isKeyUp(vk)` | Key held / released (`GetAsyncKeyState`, VK code, e.g. `0x45` for E) |
| `isKeyPressed(vk)` / `isKeyReleased(vk)` | Press / release edge; the snapshot is updated once per Lua tick and shared by all scripts (reset when the game window loses focus) |
| `isMouseButtonDown(btn)` / `isMouseButtonPressed(btn)` / `isMouseButtonReleased(btn)` | Mouse buttons: `0`/`"left"`, `1`/`"right"`, `2`/`"middle"` (also `"1"`, `"2"`, `"3"`) |
| `getScreenResolution()` → `w, h` | Game window client size (also `input.getScreenResolution`) |
| `doesFileExist(path)` → `bool` | Check whether a file exists (directories return `false`) |
| `doesDirectoryExist(path)` → `bool` | Check whether a directory exists |
| `game.getZoneName(x, y, z)` / `getZoneName(x, y, z)` / `getPlayerZone()` / `player.getZone()` → `string` / `nil` | Zone name for coordinates or the player's current position (SCM `get_name_of_zone`) |
| `getPluginDirectory()` → `string` | Plugin directory (`plugins/`) |
| `getMoonloaderVersion()` → `string` | MoonLoader version string (e.g. `1.7.6`) |
| `getWorkingDirectory([simple])` → `string` | Game directory with a trailing `\`; with `simple = true`, only the game folder name |
| `getGameDirectory()` / `getScriptsDirectory()` / `getConfigDirectory()` → `string` | Absolute paths of the game, scripts and config directories |
| `getMousePos()` / `getCursorPos()` → `x, y` | Cursor position in game window client coordinates (`nil` if unavailable) |
| `setMousePos(x, y)` / `setCursorPos(x, y)` → `bool` | Move cursor to client coordinates |
| `setCursorVisible(visible)`, `isCursorVisible()` | Show/hide system cursor and query visibility |

Aliases `isKeyJustPressed`/`wasKeyPressed` (same as `isKeyPressed`) and `isKeyJustReleased`/`wasKeyReleased` are available globally and in `input`. The `input` table mirrors these functions (`input.isKeyDown`, `input.isKeyPressed`, `input.isKeyReleased`, `input.isKeyUp`, `input.keyState(vk) -> down, pressed, released`, `input.isAnyKeyDown()`, `input.getDownKeys()`, `input.isMouseButton*`, `input.mouseButtonState(btn) -> down, pressed, released`, `input.getMousePos/setMousePos` and aliases `getCursorPos/setCursorPos`, `input.setCursorVisible/isCursorVisible`, `input.isWindowFocused`, `input.getScreenResolution`).

Inside `imgui.on_draw`, `local io = imgui.get_io()` also provides: `io.mouse_pos {x, y}`, `io.mouse_down {left, right, middle}`, `io.mouse_clicked`, `io.mouse_released`, `io.mouse_wheel`, `io.display_size {w, h}`, `io.delta_time`, `io.want_capture_mouse`, `io.want_capture_keyboard`.

Images and fonts: `imgui.load_image(path)` → `id, width, height` or `nil, err` (PNG/JPG/BMP etc. via stb_image), `imgui.image(id, w, h, [r,g,b,a])` (window widget), `imgui.draw_image(id, x, y, w, h, [r,g,b,a])` (foreground overlay), `imgui.free_image(id)`; `imgui.load_font(path, size)` → `id` or `nil, err`, `imgui.push_font(id)` / `imgui.pop_font()`. All calls only inside `on_draw`.

Overlay drawing: `imgui.draw_line`, `draw_rect`, `draw_rect_filled`, `draw_rect_filled_gradient`, `draw_circle`, `draw_circle_filled`, `draw_ellipse`, `draw_ellipse_filled`, `draw_arc`, `draw_triangle`, `draw_triangle_filled`, `draw_quad_filled`, `draw_polyline`, `draw_convex_poly_filled`, `draw_ngon`, `draw_ngon_filled`, `draw_bezier_cubic`, `draw_bezier_quadratic`, `draw_text`, `draw_text_centered`, `push_clip_rect`, `pop_clip_rect`, `measure_text` (colors are `r,g,b,a` 0..1; full signatures in README).

SCM player control: `set_player_control(playerChar, 0/1)`. Synthetic input (emulating key presses/clicks) is not part of the API.

### Memory, signatures and hooks

Base functions use `ReadProcessMemory`/`WriteProcessMemory` and `SAFE_PATCH`:

- `memory.read(address, size)`, `memory.write(address, value, size, [unprotect])` (size 1..8), `memory.valid(address, [size])`;
- `memory.getint8/16/32/64` / `setint8/16/32/64`, `getpointer/setpointer` (8 bytes), `getfloat/setfloat`, `getdouble/setdouble`;
- `memory.readString(address, [maxLen])`, `memory.writeString(address, text, [nullTerminate])`, `readBytes(address, size)`, `writeBytes(address, data, [unprotect])`.

Addresses may be numbers or `ffi.cast("uintptr_t", ...)` cdata (converted via `tonumber`); 48-bit pointers are exact in Lua `number`.

```lua
local base = memory.base()                 -- gta_vcs.exe image base
local mbase, msize = memory.module(nil)    -- main module base and size
local start, size = memory.module("user32.dll")

-- Signature search (?? — wildcard); without start/end scans the main module
local addr = memory.find("48 8B 05 ?? ?? ?? ??", base, base + 0x100000)
local hits = memory.scan("48 8B 05 ?? ?? ?? ??", base, base + msize, 16)
```

- `memory.find`/`memory.scan` patterns support `??`/`?`/`*` (any byte) and nibble masks `4?` / `?4` (e.g. `48 4?` matches bytes `0x40..0x4F`); spaces and commas between bytes are optional.
- Address arguments of `memory.*` accept numbers, `uint64_t` cdata and pointer cdata (`ffi.cast("void*", addr)`).
- `memory.protect(address, size, protection) -> ok, oldProtect`: string `"rwx"`, `"rw"`, `"rx"`, `"r"`, `"x"`, `"noaccess"`, or a numeric `PAGE_*` value;
- `memory.alloc(size) -> address` (VirtualAlloc RWX) and `memory.free(address)`;
- `memory.call(address, a1..a6) -> result` — calls a function with up to 6 integer/pointer arguments (Windows x64 integer ABI) and returns `rax` as a number; use FFI for float/double arguments and structs;
- `char.getPointer(handle)` and `player.getPointer()` return native pointers for reading fields via `memory`/FFI (offsets in `game.offsets`).

Hooks (MinHook, up to 64 at once, auto-unhooked on script unload/reload):

```lua
local id, err = memory.hook(address, function(original, a, b, c, d, e, f)
    -- a..f are up to 6 integer/pointer arguments
    -- local r = original(a, b, c, d, e, f)  -- call original manually
    -- return r                              -- override/return result
    -- return nil                            -- nothing returned: original is called automatically
    return original(a, b, c, d, e, f)
end)
print(memory.hookStats(id).calls)
memory.unhook(id) -- or memory.unhookAll()
```

- `memory.unhook(id)`, `memory.unhookAll()`, `memory.callOriginal(id, ...)`, `memory.hookEnabled(id, bool)`, `memory.hookStats(id)` → `{calls, skipped, errors, enabled, active, target}`.
- The callback is synchronous and runs on the thread that called the hooked function; arguments/return value are integers/pointers (up to 6, x64 integer ABI). **Do not call SCM commands or game API from the callback** (use `memory`, FFI, `print` only) — otherwise a timeout/deadlock is possible. The callback runs only if the Lua lock is free; if it is busy (e.g. a script waits on SCM), the hook skips the callback and calls the original (`skipped` counter). Avoid hooking hot functions unless necessary and keep callbacks light.
- On an exception inside the callback, `SAFE_PATCH` logs the error and calls the original; Lua errors increment `errors`.
- These are native function hooks, not high-level game events (`onPedKilled` etc.); gameplay/lifecycle events are implemented separately in `GameEvents`.


### Script security

Script `print()` output and security warnings/errors are shown in both `moonloader.log` and the F1 console.

Configured via `<game>/scripts/moonloader_security.ini` (`key=value`, `#` comments):

- `mode=standard|sandbox` — in `sandbox`, unsigned scripts (except `trusted=...`) run sandboxed: `ffi`, `os.execute`, `io.popen`, network modules (`socket`, `ssl`, `mime`, `http`) and `package.loadlib` are disabled; `memory` becomes read-only (`base/module/valid/read/readBytes/readString/get*/scan/find`); `io.open/io.lines/io.input/io.output/dofile/loadfile/os.remove/os.rename` are limited to the `scripts/` folder and `allow_paths=...`.
- `warn_unsigned=1|0` — log/console warnings for unsigned scripts and dangerous API usage (`ffi`, `memory.write/alloc/protect/call/hook`, `os.execute`, `io.popen`, network, etc.).
- Online signing tool: [Sign tool]({{ '/tools/sign.html' | relative_url }}). `rsa_modulus=<hex>`, `rsa_exponent=<hex>` — primary RSA public key (PKCS#1 v1.5 + SHA-256). Script signature is base64 in `<script>.lua.sig` (or `.luac.sig`); signed scripts are trusted and bypass the sandbox.
- `trusted_keys=keys/alice.pub,keys/bob.pub` — additional author public keys (paths relative to `scripts/` or absolute). Each file is `rsa_modulus=...`/`rsa_exponent=...` or PEM `-----BEGIN PUBLIC KEY-----`. All `scripts/keys/*.pub` are loaded automatically too. A signature is accepted if it matches any trusted key.
- `trusted=autoload.lua,foo.lua` — filenames allowed full access in sandbox mode.
- `ai_bridge_token=<token>` (or env `MOONLOADER_AI_TOKEN`) — enables AI Bridge auth: requests without `Authorization: Bearer <token>`, `X-Auth-Token: <token>` or `?token=<token>` get `401`.
- `allow_paths=C:\Games\GTAVCS20\logs;...` — extra allowed path prefixes (`;`/`,` separated).

## AI Bridge (HTTP API)

For AI-assisted development while the game is running, MoonLoader serves a local HTTP API (disabled by default; enable via F1 → Live Edit → Start live edit or `MOONLOADER_AI_AUTOSTART=1`) on **`http://127.0.0.1:38765/`** (override with `MOONLOADER_AI_PORT`). It listens on loopback only and has no authentication; do not expose it to untrusted networks.

```sh
curl http://127.0.0.1:38765/api/status
curl -X PUT --data-binary @my_script.lua 'http://127.0.0.1:38765/api/scripts/write?path=my_script.lua&reload=1'
curl -X POST 'http://127.0.0.1:38765/api/scripts/load?path=my_script.lua'
curl -X POST --data-binary 'player' http://127.0.0.1:38765/api/console/exec
curl -X POST --data-binary '=1+2' http://127.0.0.1:38765/api/lua
curl 'http://127.0.0.1:38765/api/log?lines=200'
curl http://127.0.0.1:38765/api/screenshot -o screenshot.png
```

Endpoints:

- `GET /api/status` — version, port, paths, SCM/player availability, player position, console state, loaded scripts.
- `GET /api/scripts` — loaded scripts and files under `scripts/`.
- `GET /api/scripts/read?path=file.lua`
- `PUT /api/scripts/write?path=file.lua[&reload=1]` — raw source in request body.
- `POST /api/scripts/delete?path=file.lua`
- `POST /api/scripts/load?path=file.lua`
- `POST /api/scripts/reload?path=file.lua` (no `path` reloads all)
- `POST /api/scripts/unload?query=name|id|file.lua`, `POST /api/scripts/pause?query=...`, `POST /api/scripts/resume?query=...`
- `POST /api/console/exec` — console command (body or `?cmd=`), returns `{"ok":...,"output":...}`.
- `POST /api/lua` — evaluate Lua in the persistent console state (stdlib/library globals, no per-script game API globals; body or `?code=`), returns captured output.
- `GET /api/log?lines=200` or `?bytes=65536` — tail `moonloader.log`.
- `GET /api/scm/search?q=driveby&limit=60` — search all 1314 SCM commands with exact signatures.
- `GET /api/screenshot` — current frame as PNG (game + ImGui overlay).
- `POST /api/console/open`, `POST /api/console/close`.
- `POST /api/console/print` — append text to the console log.
- `POST /api/assistant/text` — send text to the connected AI (Live Edit input); `GET /api/assistant/next` — pop the next message.
- `GET /api/mic/status` — microphone state, level, duration and device.
- `POST /api/mic/start`, `POST /api/mic/stop`, `POST /api/mic/enable?on=1|0` — control microphone capture.
- `GET /api/mic/latest.wav?seconds=10` — last N seconds (max 30) as 16 kHz mono 16-bit PCM WAV.
- `POST /api/voice` — raw transcript text; stored as last voice text and dispatched to Lua event `onVoiceCommand(text)`.
- `POST /api/audio/play` — raw WAV body; plays asynchronously through the speakers.
- `POST /api/audio/stop`, `GET /api/audio/status` — stop/query playback.

Mic + speaker endpoints form a full AI voice loop: microphone WAV → STT → LLM reply → TTS WAV → `POST /api/audio/play`. A ready-to-use implementation (Whisper.cpp + OpenCode agent + Piper/edge-tts) lives in [`assistant/`](https://github.com/0xcds4r/gtavcs20-moonloader/tree/main/assistant).

## FAQ

**`getPlayerPos()` returns `nil` in the menu.**
That is expected: the player ped does not exist yet in the main menu and the SCM runtime may be unavailable. Check `isPlayerPlaying()` or load a save.

**`scm.script_space()` returns `nil`.**
The SCM runtime initializes only in gameplay after loading a save.

**A script failed to load.**
Check `<game>/scripts/moonloader.log`: syntax and runtime errors are written there. You can also validate syntax in the editor (F1 → Editor → Save & Reload).

**Where are configs and drafts stored?**
Configs go to `scripts/config/`; editor drafts go to `scripts/config/drafts/`.

**Why does `memory.hook` sometimes skip the callback?**
The callback only runs when the Lua lock is free. If the Lua worker is busy (for example waiting on an SCM command), the hook skips the callback and calls the original, incrementing `skipped` in `memory.hookStats(id)`. This prevents deadlocks.

**Can I call SCM commands from a `memory.hook` callback?**
No: the callback may run on the game thread, while SCM wrappers require the Lua worker and synchronous waiting — that causes an error/timeout. Use `memory`/FFI/`print` there and perform game changes in `main()`/`lua_thread`.

**Where can I find a ready voice AI assistant?**
In the repository's `assistant/` directory — see `assistant/README.md` (`setup.sh`, `run.sh`, configured agent and knowledge base).

## Architecture

```text
src/
  common.h                     game binary signatures, offsets and vtable slots
  main.cpp                     DLL export (VCSPLUGIN_Init)
  MoonLoaderPlugin.{hpp,cpp}   plugin composition and lifecycle
  core/                        Logger, GamePaths, FileSystem, SafePatch, NativeHook (MinHook)
  game/                        D3D9FrameHook, GameMemory
  lua/                         ScriptEngine, LuaScript, LuaState, LuaThread, LuaBinder, GameApi
  scm/                         ScmBridge, ScmCommands.inc
  ui/                          ImGuiLayer, ImGuiBinder
  console/                     Console, ConsoleCommands, CodeEditor
tools/
  generate_scm_commands.py     generates the SCM command list from Sanny metadata
```

- All game-binary-dependent signatures, instruction offsets, structure offsets and vtable slots live in `src/common.h`; update that single file when the game executable changes.
- Lua scripts run on a dedicated worker thread.
- SCM calls are queued and executed on the game script thread; the caller waits for the result.
- ImGui renders on the render thread in `EndScene` under separate synchronization: script HUD frames are cached and replayed when the Lua lock is busy, while the console is always rendered fresh without the Lua lock.

## Third-party components

- **LuaJIT 2.1** — MIT, `third_party/luajit`.
- **Dear ImGui 1.92** — MIT, `third_party/imgui`.
- **MinHook** — BSD 2-Clause, `third_party/minhook` (function hooks for `memory.hook`).
- **LuaSocket 3.1** — MIT, `third_party/luasocket` (network: TCP/UDP/HTTP/FTP/SMTP, mime, ltn12).
- **Lua CJSON 2.1** — MIT, `third_party/lua-cjson` (JSON).
- **LPeg 1.0.2** — MIT, `third_party/lpeg` (PEG parsers).
- **LuaFileSystem 1.9** — MIT, `third_party/luafilesystem` (filesystem access).
- **LuaSec 1.3.2** — MIT, `third_party/luasec` (TLS/HTTPS).
- **OpenSSL 3.0.16** — Apache-2.0, `third_party/openssl` (statically linked).
- Loader headers — `include/` (submodule `gtavcs20-plugin-loader`, branch `include`).
