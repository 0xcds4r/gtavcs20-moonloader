# GTA Vice City Stories 20th Anniversary Edition — MoonLoader

**English** · [Русский](README.ru.md)

A C++ MoonLoader-style Lua scripting plugin for **GTA Vice City Stories 20th Anniversary Edition** (PC, x64), built on top of the [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader) API v3.

Lua scripts are loaded automatically from `<game>/scripts/` (including subdirectories) and can run coroutine-based game loops with `wait()`, metadata directives, script events, config files, memory/player helpers, all VCS SCM script commands, LuaJIT FFI and an ImGui overlay API.

The `include/` directory is a git submodule pointing to the `include` branch of [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader), which contains only the loader's `include/` headers (initialize submodules when cloning). The loader repository auto-syncs that branch from `main/include/`, and the `Update include submodule` workflow here updates the pinned submodule commit hourly and on every push to `main`.

## Voice AI assistant

The [`assistant/`](assistant/README.md) directory contains a ready-to-deploy voice/text AI assistant (Whisper.cpp STT + OpenCode agent + Piper/edge-tts TTS) that uses the local AI Bridge to create scripts and game scenarios by voice or text. Quick start: `bash assistant/setup.sh && bash assistant/run.sh` (details in [`assistant/README.md`](assistant/README.md), Russian).

## Documentation

- Full docs on GitHub Pages: [English](https://0xcds4r.github.io/gtavcs20-moonloader/en/) · [Русский](https://0xcds4r.github.io/gtavcs20-moonloader/ru/)
- Markdown sources: [`docs/en/index.md`](docs/en/index.md) · [`docs/ru/index.md`](docs/ru/index.md)
- [`README.ru.md`](README.ru.md) — Russian version of this README

## Features

- Native x64 C++17 plugin (`moonloader.dll`, export `VCSPLUGIN_Init`, loader API v3).
- Embedded **LuaJIT 2.1** (vendored in `third_party/luajit`), one isolated `lua_State` per script. JIT compiler, FFI (`ffi`), `jit`, `bit` and Lua 5.2 compatibility extensions are enabled (`goto`, `__len`, etc.).
- Scripts loaded from `<game>/scripts/` recursively: `*.lua` and `*.luac` in any subdirectory.
- Coroutine-based `main()` with `wait(ms)`, `wait(0)` for one frame, `wait(-1)` to park.
- Additional script threads via `lua_thread.create(fn, ...)`; event callbacks also run as coroutines and may call `wait()`.
- MoonLoader-style metadata directives (`script_name`, `script_author`, `script_authors`, `script_version`, `script_version_number`, `script_description`, `script_dependencies`, `script_moonloader`, `script_url`, `script_properties`).
- Script events: `onScriptLoad`, `onScriptTerminate`, `onScriptReload`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onWindowMessage(msg, wparam, lparam)`, lifecycle `onLoadGame()`, `onStartNewGame()`, `onSaveGame(slot)`, gameplay `onPlayerWasted`, `onPlayerRespawn`, `onWeaponFired`, `onMissionPassed`, `onPedKilled`, `onVehicleDestroyed`, `onVoiceCommand`, plus `addEventHandler(name, fn)` and `removeEventHandler(name, fn)` (returns the number of removed handlers). `require()` resolves modules from `<game>/scripts/`.
- Script management library: `script.load`, `script.find`, `script.list`, `script.get`, `script.this`; script objects expose properties and `pause` / `resume` / `unload` / `reload` / `isValid` methods.
- `inicfg.load` / `inicfg.save` INI configs stored in `<game>/scripts/config/`.
- `memory.read` / `memory.write`, `getint8/16/32/64`, `setint8/16/32/64`, `getpointer/setpointer`, `getfloat/setfloat`, `getdouble/setdouble`, `readString/writeString`, `readBytes/writeBytes`, `valid`.
- `memory.base([module])`, `memory.module([module])`, `memory.scan(pattern, [start], [end], [limit])`, `memory.find(pattern, [start], [end])`, `memory.protect(addr, size, prot)`, `memory.alloc(size)`, `memory.free(addr)`, `memory.call(addr, ...)`.
- `memory.hook(addr, fn)` (MinHook, up to 64 hooks, auto-unhook on script unload), `memory.unhook(id)`, `memory.unhookAll()`, `memory.callOriginal(id, ...)`, `memory.hookEnabled(id, bool)`, `memory.hookStats(id)`. Callback `function(original, a, b, c, d, e, f)` receives up to 6 integer/pointer args; return a number to override the result, `nil` to call the original automatically. SCM commands must not be called inside the callback; if the Lua lock is busy the callback is skipped (`skipped`) and the original runs.
- Input/cursor: `isKeyDown/isKeyUp`, `isKeyPressed/isKeyReleased`, `isMouseButtonDown/isMouseButtonPressed/isMouseButtonReleased`, `getMousePos()`, `setMousePos(x, y)`, `setCursorVisible(bool)`, `isCursorVisible()` and the `input` table (`keyState`/`mouseButtonState`); the input snapshot is updated once per Lua tick and shared by all scripts. Inside `imgui.on_draw`, `imgui.get_io()` exposes `mouse_pos`, `mouse_down`, `mouse_wheel`, `display_size`, `want_capture_mouse/keyboard`.
- `getTickCount()`.
- MoonLoader-style game API: namespaces `game`, `player`, `char`, `car` and global aliases:
  - Player: `isPlayerPlaying` (reflects actual game load state), `getPlayerPos`/`setPlayerPos`, `getPlayerCoordinates`/`setPlayerCoordinates`, `getPlayerPed`/`getPlayerPointer`, `getPlayerChar`/`getPlayerHandle`, `getPlayerHealth`/`setPlayerHealth`, `getPlayerArmour`, `getPlayerHeading`/`setPlayerHeading`, `getPlayerCar`, `isPlayerOnFoot`, `isPlayerInAnyCar`, `isPlayerDead`, `isPlayerAlive`, `getPlayerMoney`/`setPlayerMoney`/`addPlayerMoney`, `player.getWantedLevel/setWantedLevel/clearWantedLevel` (and globals `getPlayerWantedLevel/setPlayerWantedLevel/clearPlayerWantedLevel`), `player.giveWeapon/removeWeapons/setCurrentWeapon`, globals `getPlayerCurrentWeapon/getPlayerAmmoInWeapon/hasPlayerWeapon` and `getCharCurrentWeapon/getCharAmmoInWeapon/hasCharWeapon`, `player.increaseMaxHealth/increaseMaxArmour`, `player.setFrozen/setFastReload/setInfiniteSprint/setControlEnabled/addArmour`
  - Characters: `getCharPos`/`setCharPos`, `getCharCoordinates`/`setCharCoordinates`, `getCharHealth`/`setCharHealth`, `getCharArmour`, `getCharHeading`/`setCharHeading`, `getCharCar`, `isCharOnFoot`, `isCharInAnyCar`, `isCharDead`, `isCharStillAlive`, `getCharPointer(h)` (native `CPed*`)
  - Cars: `getCarPos`/`setCarPos`, `getCarCoordinates`/`setCarCoordinates`, `getCarHealth`/`setCarHealth`, `getCarHeading`/`setCarHeading`, `getCarModel`, `getCarSpeed`, `car.getMaxHealth/setMaxHealth`, `deleteCar`, `markCarAsNoLongerNeeded`
  - Misc: `getGameTimer`, `getGroundZ`, `game.getState`, `game.state`, `game.isGameLoaded`/`isLoaded`, `game.isMenuActive`, `game.skipIntro`, `game.loadSave/cancelLoadSave/getLoadStatus/saveGame/cancelSaveGame/getSaveStatus`, `game.getTimeOfDay`, `game.isModelLoaded`, `game.playSoundAt`, `game.getZoneName`, `game.offsets` (`positionX/Y/Z`, `pedInVehicleFlag`, `pedVehiclePointer`, `poolEntityStride`)
  - Player position and handle coordinates prefer the VCS SCM commands `get_char_coordinates`/`set_char_coordinates` (and `get_car_coordinates` for cars) through `ScmBridge::Invoke`; native memory access is only a fallback when the script runtime is unavailable. `getPlayerChar()` returns the SCM script handle resolved from the player ped. `getPlayerCar()`/`getCharCar()` return `nil` on foot. SCM condition commands return a `boolean` result to Lua.
- All 1314 VCS SCM commands are exposed as Lua functions (`create_object`, `create_car`, `get_car_coordinates`, `set_car_heading`, `delete_car`, `start_new_script`, `call`, `call_not`, ...), generated from `include/vcsscripting.h`; for introspection use `scm.count`, `scm.find`, `scm.describe`, `scm.invoke`, `scm.invokeSafe`, `scm.safe.*`. Commands whose names collide with Lua/core functions are available in the `scm` table (`scm.print`, `scm.wait`). Variable-length commands are supported too; see the SCM section below.
- **ImGui 1.92** overlay (`imgui` table): D3D9 `EndScene` rendering, `Reset` handling, Win32 mouse/keyboard input with capture, windows, text, buttons, checkboxes, sliders, inputs, combos, tabs, child windows, trees and `imgui.on_draw(fn)` callbacks. If the Lua worker holds its lock during a frame, the last rendered ImGui frame is replayed instead of skipping the overlay, so windows do not flicker.
- **Built-in MoonLoader Console** (toggle with **F1**), available in both gameplay and the main menu: custom dark-purple glass UI with pink/amber/teal gradient accent, sidebar navigation (Console / Scripts / Editor), timestamped colored log with All/Info/Warnings/Errors filters, command history, Tab completion, script manager cards, memory/player/Lua debug commands and an in-game monospace script editor with line numbers, syntax highlighting, autocomplete, find/replace, go-to-line, diagnostics and Save / Save & Reload. Also exposed to Lua as the `console` table (`console.exec`, `console.open`, `console.close`, `console.is_open`, `console.clear`, `console.print`).
- Lua scripts run on a dedicated worker thread; SCM wrappers block until the game script thread completes them and return output parameters as Lua results. SCM calls rotate through call slots and encode input operands as immediates, avoiding script slot collisions and local-variable setup issues. ImGui draw callbacks run on the render thread under a lock, and a busy script never makes the overlay disappear.
- Frame ticking and overlay rendering via a minimal `Direct3DCreate9` / `IDirect3DDevice9::EndScene` / `Reset` hook.
- Logs to `<game>/scripts/moonloader.log`.
- **AI Bridge**: local HTTP API on `http://127.0.0.1:38765/` for AI agents to list/read/write scripts, load/reload/unload/pause/resume them, execute console commands and Lua, read logs and capture the current screen as PNG. Bound to loopback only.
- **SAFE_PATCH crash guard**: native exceptions from Lua threads (including FFI misuse), memory helpers, ImGui callbacks, console Lua and game-thread SCM command handlers are caught via a vectored exception handler and logged instead of crashing the game; the faulty script is paused.

## Architecture (C++17, OOP)

The plugin is split into small single-responsibility classes:

```
src/
  common.h                     game binary signatures, offsets and vtable slots
  main.cpp                     DLL export (VCSPLUGIN_Init)
  MoonLoaderPlugin.{hpp,cpp}   plugin composition root / lifecycle
  core/
    Logger.{hpp,cpp}           thread-safe file logger with timestamps
    GamePaths.{hpp,cpp}        discovers game/, plugins/, scripts/, scripts/config/
    FileSystem.{hpp,cpp}       recursive file scanning, text read/write, paths
    SafePatch.{hpp,cpp}        vectored exception handler / native crash guard
    NativeHook.{hpp,cpp}       function hooks via MinHook (Lua `memory.hook`)
  game/
    IFrameHook.hpp             abstract frame-source interface
    D3D9FrameHook.{hpp,cpp}    D3D9 CreateDevice/EndScene/Reset hooks
    GameMemory.{hpp,cpp}       resolves player ped, coordinates and SCM player handle
  lua/
    IScript.hpp                abstract script interface + ScriptMetadata
    ScriptEngine.{hpp,cpp}     owns scripts, loading/reloading, events, ticking, render lock
    LuaState.{hpp,cpp}         RAII wrapper around lua_State, load/pcall/traceback
    LuaThread.{hpp,cpp}        coroutine handle with wait scheduling
    LuaScript.{hpp,cpp}        IScript implementation: state, threads, metadata, events, ImGui callbacks
    LuaBinder.{hpp,cpp}        builds the Lua API (globals, libraries, metatables, userdata)
    GameApi.{hpp,cpp}          MoonLoader-style player/char/car API backed by SCM and GameMemory
  scm/
    ScmBridge.{hpp,cpp}        queues SCM commands into shared script runtime and converts results
    ScmCommands.inc            generated descriptors for all 1314 VCS SCM commands
  ui/
    ImGuiLayer.{hpp,cpp}       ImGui context, D3D9 backend, WndProc hook, render frame / replay
    ImGuiBinder.{hpp,cpp}      Lua `imgui` API
  console/
    Console.{hpp,cpp}          console state, command registry, tabs, script editor, F1 toggle
    ConsoleCommands.{hpp,cpp}  built-in debug/script/editor commands
    CodeEditor.{hpp,cpp}       custom Lua code editor widget with highlighting/diagnostics
tools/
  generate_scm_commands.py     regenerates src/scm/ScmCommands.inc from Sanny metadata
```

Design principles used:

- **Encapsulation:** each class hides its own resources (`LuaState` owns `lua_State*`, `LuaScript` owns coroutines and event/ImGui refs, `Logger` owns its lock, `ImGuiLayer` owns D3D9/WndProc state).
- **Abstraction / polymorphism:** `IScript` is implemented by `LuaScript`; `IFrameHook` is implemented by `D3D9FrameHook`; `ScriptEngine` depends only on the interfaces.
- **Composition:** `MoonLoaderPlugin` composes `GamePaths`, `Logger`, `GameMemory`, `ImGuiLayer`, `D3D9FrameHook` and `ScriptEngine`.
- **RAII:** Lua states, script objects, threads and logger locks are cleaned up automatically; `ScriptEngine::ExecutionContextGuard` restores current script/thread context.
- **Single responsibility:** path discovery, logging, Lua binding, coroutine scheduling, event dispatch, SCM bridging, ImGui binding and frame hooking are separate classes.
- **Single source of binary knowledge:** all game signatures, instruction offsets, structure offsets and vtable slots are in `src/common.h`; update it alone when the game binary changes.

## Build

Requirements: `x86_64-w64-mingw32-g++`, `x86_64-w64-mingw32-gcc`, host `gcc`, GNU `make`.

```sh
git clone --recursive https://github.com/0xcds4r/gtavcs20-moonloader.git
cd gtavcs20-moonloader
# or, in an existing clone:
git submodule update --init --recursive

make -j8
make install GAME_DIR=/path/to/GTAVCS20
```

On Windows, build `moonloader.dll` (or unpack the release ZIP) and run `install.cmd` (or `powershell -ExecutionPolicy Bypass -File install.ps1`); it copies the DLL into `<GTAVCS20>\plugins\`, creates `scripts\`, installs `example.lua` if missing, and copies the loader audio DLLs when present. `tests\windows_smoke.cmd` runs the in-game Lua smoke test on a native Windows installation.

The Makefile builds a static LuaJIT library from `third_party/luajit` with `LUAJIT_ENABLE_FFI=1` and `LUAJIT_ENABLE_LUA52COMPAT`, compiles ImGui from `third_party/imgui`, and links everything into `moonloader.dll`. `make install` copies `moonloader.dll` to `<game>/plugins/` and creates `<game>/scripts/`.

GitHub Actions workflows:

- `build.yml` — builds `moonloader.dll` on pushes/PRs and publishes releases with `plugins/moonloader.dll` and `scripts/*.lua` on version tags `v*`.
- `update-include.yml` — hourly updates the `include` submodule to the latest loader `include` branch.
- In `gtavcs20-plugin-loader`, `sync-include.yml` mirrors `main/include/` into the `include` branch.

## Installation

1. [Install the plugin loader](https://github.com/0xcds4r/gtavcs20-plugin-loader/releases/latest) into the game folder.
2. Copy `moonloader.dll` into `<game>/plugins/`.
3. Put `.lua` / `.luac` scripts into `<game>/scripts/` (subdirectories are supported).
4. Start the game. Check `<game>/scripts/moonloader.log`.

## Minimal script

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

Example: `examples/example.lua` is the single example in the repository: empty handlers for every event (`onScriptLoad`, `onScriptTerminate`, `onScriptReload`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onWindowMessage`, `onLoadGame`, `onStartNewGame`, `onSaveGame`, `onPlayerWasted`, `onPlayerRespawn`, `onWeaponFired`, `onMissionPassed`, `onPedKilled`, `onVehicleDestroyed`, `onVoiceCommand`) with no logic, plus a LuaJIT FFI example in `main()`. It is also packaged into `scripts/` in the release ZIP.

## Supported Lua API

Metadata: `script_name`, `script_author`, `script_authors`, `script_version`, `script_version_number`, `script_description`, `script_dependencies`, `script_moonloader`, `script_url`, `script_properties`.

Core: `print(...)`, `wait(ms)`, `thisScript()`, `reloadScripts()`, `addEventHandler(event, fn)`, `getTickCount()`, `isKeyDown(vk)`, `isKeyPressed(vk)`, `isMouseButtonDown(btn)`, `isMouseButtonPressed(btn)`, `getMousePos()`, `setMousePos(x, y)`, `setCursorVisible(bool)`, `isCursorVisible()`, `isPlayerPlaying()`, `getPlayerPos()`, `getPlayerPed()`.

LuaJIT: standard `jit`, `bit`, `ffi` modules are loaded and ready; `require("ffi")` works for calling Win32/game functions and defining structs.

Bundled libraries (available through `require` in every script):

- **LuaSocket 3.1** — `socket` (`tcp`, `udp`, `connect`, `bind`, `select`, `dns`, `gettime`), `socket.http` (`request`), `socket.url`, `socket.headers`, `socket.ftp`, `socket.smtp`, `socket.tp`, `ltn12`, `mime`;
- **Lua CJSON 2.1** — `cjson`, `cjson.safe` (`encode`, `decode`);
- **LPeg 1.0.2** — `lpeg` (`match`, `P`, `R`, `S`, `C`, `Ct`, `Cc`, `V`, `Grammar`);
- **LuaFileSystem 1.9** — `lfs` (`currentdir`, `chdir`, `attributes`, `mkdir`, `rmdir`, `dir`, `touch`, `lock_dir`);
- **LuaSec 1.3.2 + OpenSSL 3.0.16** — `ssl`, `ssl.https` (`https.request`), `ssl.core`, `ssl.context`, `ssl.x509`, `ssl.config`; TLS/HTTPS works out of the box.

HTTPS example:

```lua
local https = require("ssl.https")
local body, code = https.request("https://example.com/")
print(code, body and #body)
```

`ssl.https` defaults to `verify = "none"`; for certificate verification use `ssl.wrap`/`ssl.newcontext` with `verify = "peer"` and `cafile = "path/to/ca-bundle.pem"` (no CA bundle is bundled).

Libraries:

- `script.load(file)`, `script.find(name)`, `script.list()`, `script.get(id)`, `script.this`
- `lua_thread.create(fn, ...)` (thread object has `status()` and `terminate()`)
- `inicfg.load([defaultTable], [file])`, `inicfg.save(table, [file])` — files live in `scripts/config/`
- `memory.read(address, size)`, `memory.write(address, value, size, [unprotect])`, `getint8/16/32/64`, `setint8/16/32/64`, `getpointer/setpointer`, `getfloat/setfloat`, `getdouble/setdouble`, `readString/writeString`, `readBytes/writeBytes`, `valid`
- `memory.base([module])`, `memory.module([module])`, `memory.scan(pattern, [start], [end], [limit])`, `memory.find(pattern, [start], [end])`, `memory.protect(addr, size, prot)`, `memory.alloc(size)`, `memory.free(addr)`, `memory.call(addr, ...)`
- `memory.hook(addr, fn)` (MinHook, up to 64 hooks), `memory.unhook(id)`, `memory.unhookAll()`, `memory.callOriginal(id, ...)`, `memory.hookEnabled(id, bool)`, `memory.hookStats(id)` (callback: integer/pointer args up to 6; `nil` → call original, number → override result; no SCM in callback; skipped when Lua lock is busy)
- `game.isPlayerPlaying()`, `game.getPlayerPos()`, `game.getPlayerPed()`, `game.print(...)`
- MoonLoader-style game API (see the feature list above for all player/char/car functions)
- All SCM commands globally and in `scm.*` (e.g. `create_car(...)`, `scm.wait(...)`).

### SCM variable-length commands

The three SCM commands with variable-length argument lists are supported:

```lua
-- label is an SCM bytecode offset (e.g. a main.scm label).
start_new_script(label, arg1, arg2, ...)       -- 0x0024, 0x00 terminator is added automatically

call(argsCount, outCount, localsBaseIndex, label, arg1, arg2, ...)       -- 0x037B
call_not(argsCount, outCount, localsBaseIndex, label, arg1, arg2, ...)   -- 0x037A
```

`argsCount` must equal the number of trailing arguments. Lua numbers are encoded as 32-bit integers when they are integral and inside the signed 32-bit range, otherwise as 32-bit floats. Use `scm.int(value)` and `scm.float(value)` to force a type (for example `scm.float(1.0)`); strings are encoded as SCM strings, booleans as integer 0/1. `scm.script_space()` returns `baseAddress, size` of the SCM script space while the script VM is available (returns `nil` in the main menu before a save is loaded).

### ImGui API

Register a render callback once; it is called every frame during D3D9 `EndScene`:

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

Available functions: `imgui.on_draw(fn)`, `imgui.clear_draw()`, `imgui.is_ready()`, `imgui.begin_window(title, [flags])`, `imgui.end_window()`, `imgui.text(text)`, `imgui.text_colored(text, r, g, b, [a])`, `imgui.text_wrapped(text)`, `imgui.bullet()`, `imgui.bullet_text(text)`, `imgui.separator()`, `imgui.spacing()`, `imgui.new_line()`, `imgui.same_line([offset])`, `imgui.button(label)`, `imgui.small_button(label)`, `imgui.checkbox(label, value)`, `imgui.slider_float(label, value, min, max, [format])`, `imgui.slider_int(label, value, min, max)`, `imgui.drag_float(label, value, speed, [min], [max])`, `imgui.drag_int(label, value, speed, [min], [max])`, `imgui.input_text(label, value, [maxLen])`, `imgui.input_multiline(label, value, [maxLen], [w], [h])`, `imgui.input_int(label, value)`, `imgui.input_float(label, value)`, `imgui.combo(label, currentIndex, items)`, `imgui.progress_bar(fraction, [w], [h], [overlay])`, `imgui.collapsing_header(label)`, `imgui.tree_node(label)`, `imgui.tree_pop()`, `imgui.begin_child(id, [w], [h], [border])`, `imgui.end_child()`, `imgui.begin_tab_bar(id)`, `imgui.end_tab_bar()`, `imgui.begin_tab_item(label)`, `imgui.end_tab_item()`, `imgui.begin_group()`, `imgui.end_group()`, `imgui.set_next_window_pos(x, y, [cond])`, `imgui.set_next_window_size(w, h, [cond])`, `imgui.set_next_window_collapsed(bool, [cond])`, `imgui.get_window_pos()`, `imgui.get_window_size()`, `imgui.calc_text_size(text)`, `imgui.is_item_hovered()`, `imgui.is_item_clicked([button])`, `imgui.color_edit3(label, r, g, b)`, `imgui.push_item_width(width)`, `imgui.pop_item_width()`, `imgui.get_io()`, `imgui.measure_text(text, [size])`.
Screen overlay drawing (foreground draw list): `imgui.draw_line(x1,y1,x2,y2,r,g,b,a,[thickness])`, `imgui.draw_rect(x,y,w,h,r,g,b,a,[thickness],[rounding])`, `imgui.draw_rect_filled(x,y,w,h,r,g,b,a,[rounding])`, `imgui.draw_rect_filled_gradient(x,y,w,h,r1,g1,b1,a1,r2,g2,b2,a2,[vertical])`, `imgui.draw_circle(x,y,radius,r,g,b,a,[thickness])`, `imgui.draw_circle_filled(x,y,radius,r,g,b,a)`, `imgui.draw_ellipse(cx,cy,rx,ry,r,g,b,a,[thickness],[rotation],[segments])`, `imgui.draw_ellipse_filled(cx,cy,rx,ry,r,g,b,a,[rotation],[segments])`, `imgui.draw_arc(cx,cy,radius,startDeg,endDeg,r,g,b,a,[thickness],[segments])`, `imgui.draw_triangle(x1,y1,x2,y2,x3,y3,r,g,b,a,[thickness])`, `imgui.draw_triangle_filled(x1,y1,x2,y2,x3,y3,r,g,b,a)`, `imgui.draw_quad_filled(x1,y1,x2,y2,x3,y3,x4,y4,r,g,b,a)`, `imgui.draw_polyline(points,r,g,b,a,[thickness],[closed])`, `imgui.draw_convex_poly_filled(points,r,g,b,a)`, `imgui.draw_ngon(cx,cy,radius,sides,r,g,b,a,[thickness])`, `imgui.draw_ngon_filled(cx,cy,radius,sides,r,g,b,a)`, `imgui.draw_bezier_cubic(x1,y1,c1x,c1y,c2x,c2y,x2,y2,r,g,b,a,[thickness],[segments])`, `imgui.draw_bezier_quadratic(x1,y1,cx,cy,x2,y2,r,g,b,a,[thickness],[segments])`, `imgui.draw_text(x,y,text,r,g,b,a,[size])`, `imgui.draw_text_centered(cx,cy,text,r,g,b,a,[size])`, `imgui.push_clip_rect(x,y,w,h,[intersect])`, `imgui.pop_clip_rect()`. `points` is an array of `{x,y}`. `get_io()` also exposes `mouse_clicked` and `mouse_released` (`left/right/middle`). Tables `imgui.window_flags` and `imgui.cond` contain common constants. Camera: `camera.set_free(x, y, z, yawDeg, pitchDeg)` / `camera.disable_free()` / `camera.is_free()` (game fixed camera, both SCM calls in one script tick), `setGameInputBlocked(bool)`.

ImGui functions (except `on_draw`, `clear_draw`, `is_ready`) may only be called from inside an `on_draw` callback. `on_draw` callbacks run on the render thread; don't call `wait()` there. Do not call game API/SCM functions (such as `getPlayerPos`, `getPlayerHealth`, SCM commands) inside `on_draw` either: poll them in `main()`/`lua_thread` with `wait()` and render cached values.

## Built-in Console (F1)

Press **F1** at any time (in the main menu or during gameplay) to open or close the MoonLoader Console. While open, keyboard and mouse input is captured by the console; DirectInput, mouse recentering and cursor clipping calls from the game are neutralized so the software cursor moves freely, and closing the console returns input to the game.

The console has four tabs:

- **Console** — colored output log with line wrapping, context-menu copy, Clear / Copy output / Help buttons, command input with **Tab** completion and **Up/Down** history.
- **Scripts** — loaded scripts table (ID, name, status, file) with Pause / Resume / Reload / Unload / Edit / Delete buttons, plus a recursive list of script files with Edit, Load / Reload and Delete, filter fields, Reload all and a New Script dialog. Double-click a script or file to open it in the editor.
- **Editor** — built-in Lua editor for files under `scripts/` with multiple file tabs, line numbers, Lua syntax highlighting, current-line/error-line highlighting, indent guides, matching brackets and `end` highlighting, autosave drafts with recovery, and a monospace font. Toolbar: **Save** (disabled when saved, Ctrl+S), **Save & Reload** (Ctrl+Enter, validates Lua syntax before saving/reloading), **Reload from disk** and **Close** (both confirm when there are unsaved changes). Editing supports auto-indent, Tab/Shift+Tab block indent, Ctrl+/ comment toggle, auto-pairing brackets/quotes, deep undo/redo (Ctrl+Z/Ctrl+Y), Ctrl+wheel zoom and horizontal scrolling for long lines. Navigation: Find (Ctrl+F), Find & Replace (Ctrl+H), Go to line (Ctrl+G), Ln/Col in the status bar, and MoonLoader API autocomplete on typing or Ctrl+Space. Syntax errors show a red gutter marker, highlighted line and a diagnostic panel with the line number; closing the console with F1 while dirty asks to save/discard.
- When the Lua lock is busy (a script/AI is waiting on SCM calls), the console still opens and renders every frame in view-only mode without freezing; interactivity returns as soon as the lock is free.
- **Live Edit** — controls the AI Bridge (server is off by default; click **Start live edit**): start / stop / restart the local HTTP server, copy its URL, see running state, port, total request count and a live table of recent AI requests. At the top of the tab there is a **Write to AI by text...** field + **Send** button (messages go to the connected AI via `POST /api/assistant/text`). It also has a **Listen microphone (live)** checkbox: enables 16 kHz mono microphone capture with a live level meter; audio is available to AI via `GET /api/mic/latest.wav?seconds=10` and transcripts can be delivered with `POST /api/voice` to Lua `onVoiceCommand(text)` handlers.
- Text inputs support Unicode/Cyrillic (including Russian keyboard layouts under Wine).

### Console commands

Type `help` in the console or `help <command>` for details. Categories:

- **General:** `help` (alias `?`), `commands [filter]`, `clear` (`cls`), `echo <text...>`, `close`, `version`, `status`, `tab <console|scripts|editor|live>`, `fps`
- **Scripts:** `script` (`scripts`) with subcommands `list`, `info <name|id>`, `load <file>`, `reload [name|id|all]`, `unload <name|id>`, `pause <name|id>`, `resume <name|id>`, `edit [file|name]`, `files [filter]`, `new <file>`, `dir`, `save`, `delete <file>`; top-level `reload`, `unload`, `pause`, `resume`
- **Editor:** `edit [file|name]`, `cat <file>`
- **Debug:** `player` (ped address, script handle + coordinates), `mem` (`memory`) with `read`, `write`, `i8`, `i16`, `i32`, `u32`, `f32`, `f64`; `scm` (runtime/script space status); `lua <code>` (persistent LuaJIT evaluator, `lua =1+2` returns a value, `print` goes to console output); `log` (`tail [n]`, `path`, `clear`)

Scripts can also call the console API: `console.exec(command) -> ok, output`, `console.open()`, `console.close()`, `console.is_open()`, `console.clear()`, `console.print(...)`.

## AI Bridge (HTTP API)

MoonLoader starts a local HTTP server on **`http://127.0.0.1:38765/`** (override with the `MOONLOADER_AI_PORT` environment variable) so an AI agent can develop and test scripts while the game is running. It listens on loopback only and has no authentication; do not expose the port to untrusted networks.

Quick examples:

```sh
# Overview and loaded scripts
curl http://127.0.0.1:38765/api/status

# Write a Lua script (raw request body) and load it
curl -X PUT --data-binary @my_script.lua 'http://127.0.0.1:38765/api/scripts/write?path=my_script.lua'
curl -X POST 'http://127.0.0.1:38765/api/scripts/load?path=my_script.lua'

# Rewrite and reload a loaded script in one request
curl -X PUT --data-binary @my_script.lua 'http://127.0.0.1:38765/api/scripts/write?path=my_script.lua&reload=1'

# Execute a console command or Lua in the console evaluator
curl -X POST --data-binary 'player' http://127.0.0.1:38765/api/console/exec
curl -X POST --data-binary '=1+2' http://127.0.0.1:38765/api/lua

# Read log tail and capture the current frame (game + ImGui overlay)
curl 'http://127.0.0.1:38765/api/log?lines=200'
curl http://127.0.0.1:38765/api/screenshot -o screenshot.png
```

Endpoints:

- `GET /api/status` — version, port, paths, SCM/player availability, player position, console state, loaded scripts.
- `GET /api/scripts` — loaded scripts and files under `scripts/`.
- `GET /api/scripts/read?path=file.lua` — read a script file.
- `PUT /api/scripts/write?path=file.lua[&reload=1]` — write raw Lua source from the request body and optionally reload the loaded script.
- `POST /api/scripts/delete?path=file.lua` — unload and delete a script.
- `POST /api/scripts/load?path=file.lua` — load a script from disk.
- `POST /api/scripts/reload?path=file.lua` — reload one script (omitting `path` reloads all scripts).
- `POST /api/scripts/unload?query=name|id|file.lua`, `POST /api/scripts/pause?query=...`, `POST /api/scripts/resume?query=...`.
- `POST /api/console/exec` — execute a console command (body or `?cmd=`); returns `{"ok":...,"output":...}`.
- `POST /api/lua` — evaluate Lua in the persistent console Lua state (standard Lua/library globals, no per-script game API globals; body or `?code=`); returns captured output. Use `/api/console/exec` for `player`, `scm`, `lua` and other console commands.
- `GET /api/log?lines=200` (or `?bytes=65536`) — tail `moonloader.log`.
- `GET /api/scm/search?q=driveby&limit=60` — search all 1314 VCS SCM commands and return exact signatures plus Sanny description and named parameters (name/type/direction).
- `GET /api/screenshot` — current frame as `image/png`.
- `POST /api/console/open`, `POST /api/console/close`.
- `POST /api/console/print` — append raw text to the in-game console log (used for voice transcript/replies and AI actions).
- `POST /api/assistant/text` — send a text message to the connected AI (Live Edit input); `GET /api/assistant/next` — pop the next queued message.
- `GET /api/mic/status` — microphone state, level, duration and device.
- `POST /api/mic/start`, `POST /api/mic/stop`, `POST /api/mic/enable?on=1|0` — control microphone capture.
- `GET /api/mic/latest.wav?seconds=10` — last N seconds (max 30) as 16 kHz mono 16-bit PCM WAV.
- `POST /api/voice` — raw transcript text; stored as last voice text and dispatched to Lua event `onVoiceCommand(text)`.
- `POST /api/audio/play` — raw WAV body; plays asynchronously through the game/speakers.
- `POST /api/audio/stop`, `GET /api/audio/status` — stop/query AI voice playback.

Together the microphone and speaker endpoints give a connected AI a full voice conversation loop: poll `/api/mic/status` + fetch `/api/mic/latest.wav`, transcribe with any STT, generate a reply and synthesize WAV (e.g. Piper/edge-tts/Whisper), then `POST /api/audio/play`.

## Notes and limitations

- `start_new_script`, `call` and `call_not` operate on SCM bytecode labels inside the script space; use `scm.script_space()` or labels from `main.scm` as targets. All 1314 VCS SCM commands are exposed and encode their operands natively.
- `onExitScript` / `onQuitGame` callbacks should not yield via `wait()`, since the script state is being torn down. Other event callbacks and `main()` can use `wait()`.
- `getPlayerPos()` / `getPlayerPed()` return available data only during actual gameplay (in the main menu the player ped may not exist yet).
- ImGui is rendered as an overlay in `EndScene`; script HUD and the console are rendered in separate passes (HUD cached/replayed while the Lua lock is busy, console always live). Mouse and keyboard messages are consumed only while an ImGui window wants capture; the game's own input works otherwise.
- `memory.hook` callbacks are synchronous, use integer/pointer x64 ABI (up to 6 args), cannot call SCM/game API, and are skipped if the Lua lock is busy (`skipped` in `memory.hookStats`).
- Runtime script errors are logged to `scripts/moonloader.log` and do not terminate the game.

## Third-party

- LuaJIT 2.1 (MIT license) is vendored in `third_party/luajit/`.
- Dear ImGui 1.92 (MIT license) is vendored in `third_party/imgui/`.
- MinHook (BSD 2-Clause license) is vendored in `third_party/minhook/`.
- LuaSocket 3.1 (MIT) — `third_party/luasocket/`.
- Lua CJSON 2.1 (MIT) — `third_party/lua-cjson/`.
- LPeg 1.0.2 (MIT) — `third_party/lpeg/`.
- LuaFileSystem 1.9 (MIT) — `third_party/luafilesystem/`.
- LuaSec 1.3.2 (MIT) — `third_party/luasec/`.
- OpenSSL 3.0.16 (Apache-2.0) — `third_party/openssl/` (statically linked).
- Loader headers in `include/` come from the `include` branch of the gtavcs20-plugin-loader submodule (only that folder is checked out; API v3).
