# GTA Vice City Stories 20th Anniversary Edition — MoonLoader

A C++ MoonLoader-style Lua scripting plugin for **GTA Vice City Stories 20th Anniversary Edition** (PC, x64), built on top of the [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader) API v3.

Lua scripts are loaded automatically from the game's `scripts/` directory and can run coroutine-based game loops with `wait()`, metadata directives, script events, config files, basic memory/player helpers and all VCS SCM script commands.

The `include/` directory is a git submodule pointing to the `include` branch of [gtavcs20-plugin-loader](https://github.com/0xcds4r/gtavcs20-plugin-loader), which contains only the loader's `include/` headers (initialize submodules when cloning). The loader repository auto-syncs that branch from `main/include/`, and the `Update include submodule` workflow here updates the pinned submodule commit hourly and on every push to `main`.

## Features

- Native x64 C++17 plugin (`moonloader.dll`, export `VCSPLUGIN_Init`, loader API v3).
- Embedded **Lua 5.1.5** (vendored in `third_party/lua`), one isolated `lua_State` per script.
- Scripts loaded from `<game>/scripts/*.lua` and `*.luac` (top-level files, no subdirectories).
- Coroutine-based `main()` with `wait(ms)`, `wait(0)` for one frame, `wait(-1)` to park.
- Additional script threads via `lua_thread.create(fn, ...)`.
- MoonLoader-style metadata directives (`script_name`, `script_author`, `script_authors`, `script_version`, `script_version_number`, `script_description`, `script_dependencies`, `script_moonloader`, `script_url`, `script_properties`).
- Script events: `onScriptLoad`, `onScriptTerminate`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, plus `addEventHandler(name, fn)`.
- Script management library: `script.load`, `script.find`, `script.list`, `script.get`, `script.this`; script objects expose properties and `pause` / `resume` / `unload` / `reload` / `isValid` methods.
- `inicfg.load` / `inicfg.save` INI configs stored in `<game>/scripts/config/`.
- `memory.read` / `memory.write` and typed `getint8/16/32`, `setint8/16/32`, `getfloat`, `setfloat`.
- `isKeyDown(vk)`, `getTickCount()`.
- VCS player helpers: `isPlayerPlaying()`, `getPlayerPos()` (also `game.isPlayerPlaying`, `game.getPlayerPos`).
- All 1314 VCS SCM commands are exposed as Lua functions (`create_object`, `create_car`, `get_car_coordinates`, `set_car_heading`, `delete_car`, ...), generated from `include/vcsscripting.h`. Commands whose names collide with Lua/core functions are available in the `scm` table (`scm.print`, `scm.wait`). The 3 variable-length commands (`start_new_script`, `call`, `call_not`) raise an error from Lua.
- Lua scripts run on a dedicated worker thread; SCM command wrappers block until the game script thread completes them and return output parameters as Lua results.
- Frame ticking via a minimal `Direct3DCreate9` / `IDirect3DDevice9::EndScene` hook.
- Logs to `<game>/scripts/moonloader.log`.

## Architecture (C++17, OOP)

The plugin is split into small single-responsibility classes:

```
src/
  main.cpp                     DLL export (VCSPLUGIN_Init)
  MoonLoaderPlugin.{hpp,cpp}   plugin composition root / lifecycle
  core/
    Logger.{hpp,cpp}           thread-safe file logger with timestamps
    GamePaths.{hpp,cpp}        discovers game/, plugins/, scripts/, scripts/config/
  game/
    IFrameHook.hpp             abstract frame-source interface
    D3D9FrameHook.{hpp,cpp}    concrete D3D9 EndScene frame hook
    GameMemory.{hpp,cpp}       resolves player ped and reads player coordinates
  lua/
    IScript.hpp                abstract script interface + ScriptMetadata
    ScriptEngine.{hpp,cpp}     owns scripts, loading/reloading, events, ticking
    LuaState.{hpp,cpp}         RAII wrapper around lua_State, load/pcall/traceback
    LuaThread.{hpp,cpp}        coroutine handle with wait scheduling
    LuaScript.{hpp,cpp}        IScript implementation: state, threads, metadata, events
    LuaBinder.{hpp,cpp}        builds the Lua API (globals, libraries, metatables, userdata)
```

Design principles used:

- **Encapsulation:** each class hides its own resources (`LuaState` owns `lua_State*`, `LuaScript` owns coroutines and event refs, `Logger` owns its `CRITICAL_SECTION`).
- **Abstraction / polymorphism:** `IScript` is implemented by `LuaScript`; `IFrameHook` is implemented by `D3D9FrameHook`; `ScriptEngine` depends only on the interfaces.
- **Composition:** `MoonLoaderPlugin` composes `GamePaths`, `Logger`, `GameMemory`, `D3D9FrameHook` and `ScriptEngine`.
- **RAII:** Lua states, script objects, threads and logger locks are cleaned up automatically; `ScriptEngine::ExecutionContextGuard` restores current script/thread context.
- **Single responsibility:** path discovery, logging, Lua binding, coroutine scheduling, event dispatch and frame hooking are separate classes.

## Build

Requirements: `x86_64-w64-mingw32-g++`, `x86_64-w64-mingw32-gcc`, `make`.

```sh
git clone --recursive https://github.com/0xcds4r/gtavcs20-moonloader.git
cd gtavcs20-moonloader
# or, in an existing clone:
git submodule update --init --recursive

make -j8
make install GAME_DIR=/path/to/GTAVCS20
```

`make install` copies `moonloader.dll` to `<game>/plugins/` and creates `<game>/scripts/`.

## Installation

1. Install the plugin loader `libmpg123-0.dll` (API v3, loader v0.5.17 or newer) into the game folder.
2. Copy `moonloader.dll` into `<game>/plugins/`.
3. Put `.lua` / `.luac` scripts into `<game>/scripts/`.
4. Start the game. Check `<game>/scripts/moonloader.log`.

## Minimal script

```lua
script_name("My Script")
script_author("Me")
script_version("1.0")

function main()
    print("Hello from VCS MoonLoader!")
    while true do
        wait(1000)
        local x, y, z = getPlayerPos()
        if x then
            print(string.format("player: %.1f %.1f %.1f", x, y, z))
        end
    end
end
```

See `examples/hello.lua` for a slightly larger example.

## Supported Lua API

Metadata: `script_name`, `script_author`, `script_authors`, `script_version`, `script_version_number`, `script_description`, `script_dependencies`, `script_moonloader`, `script_url`, `script_properties`.

Core: `print(...)`, `wait(ms)`, `thisScript()`, `reloadScripts()`, `addEventHandler(event, fn)`, `getTickCount()`, `isKeyDown(vk)`.

Libraries:

- `script.load(file)`, `script.find(name)`, `script.list()`, `script.get(id)`, `script.this`
- `lua_thread.create(fn, ...)` (thread object has `status()` and `terminate()`)
- `inicfg.load([defaultTable], [file])`, `inicfg.save(table, [file])` — files live in `scripts/config/`
- `memory.read(address, size)`, `memory.write(address, value, size, [unprotect])`, typed `getint8/16/32`, `setint8/16/32`, `getfloat`, `setfloat`
- `game.isPlayerPlaying()`, `game.getPlayerPos()`, `game.print(...)`

Player status check: `isPlayerPlaying()` / `getPlayerPos()` return available data only during actual gameplay (in the main menu the player ped may not exist yet).

## Notes and limitations

- This is an initial MoonLoader implementation for VCS, not a full port of SA-MP/GTA San Andreas MoonLoader API. GTA SA-specific functions (SA-MP, CLEO opcodes, D3D drawing helpers, rendering, game opcode wrappers) are not implemented yet.
- Since VCS has no SA-style ped handles, `getPlayerPos()` is a VCS-specific convenience helper returning the player object's position.
- Scripts ending without any `main()` loop and without any event handler(s) are removed automatically.
- Event callbacks cannot call `wait()` directly (same as MoonLoader); use `lua_thread.create()` or keep a main loop instead.
- Runtime script errors are logged to `scripts/moonloader.log` and do not terminate the game.

## Third-party

- Lua 5.1.5 (MIT license) is vendored in `third_party/lua/`.
- Loader headers in `include/` come from the `include` branch of the gtavcs20-plugin-loader submodule (only that folder is checked out; API v3).
