# GTA Vice City Stories 20th Anniversary Edition + MoonLoader — voice AI knowledge base

## Game
- GTA Vice City Stories (VCS), set in Vice City in 1984, the main character is Victor Vance. 20th Anniversary Edition on PC (x64), D3D9 renderer.
- Open world: Vice City districts (Downtown, Little Haiti, Little Havana, Viceport, Washington Beach, Ocean Beach, Vice Point, Prawn Island, Starfish Island, Leaf Links, Escobar International Airport, Fort Baxter), Empire Building (business empire), missions, side jobs.
- PC controls are standard GTA (WASD/arrows, mouse, Enter/F — get into/out of a car, Space — handbrake, LMB — fire, Tab — map/phone, etc.). Do not invent non-standard keys if you are not sure.

## MoonLoader API (our plugin)
- Scripts live in `<game>/scripts/*.lua` (recursively), each script in its own `lua_State` (LuaJIT 2.1 + FFI).
- Structure:
```lua
script_name("Name")
script_author("Author")
script_version("1.0")

function main()
    while true do
        wait(500)
        -- code
    end
end
```
- `wait(ms)` — coroutine pause; `wait(0)` — next frame; `wait(-1)` — park forever.
- `main()` and event handlers are coroutines, so `wait` is allowed. In `imgui.on_draw` you cannot `wait` and cannot call the game API/SCM.
- Events: `onScriptLoad`, `onScriptTerminate`, `onSystemInitialized`, `onScriptMessage`, `onExitScript`, `onQuitGame`, `onVoiceCommand(text)`; you can use `addEventHandler(name, fn)`.
- Threads: `lua_thread.create(fn, ...)`; a thread has `status()`, `terminate()`.
- Metadata: `script_name`, `script_author`, `script_version`, `script_description`, etc.
- Config: `inicfg.load(defaultTable, "file.ini")`, `inicfg.save(tbl, "file.ini")` (files in `scripts/config/`).
- Memory: `memory.read(addr, size)`, `memory.write(addr, val, size, unprotect)`, `getint8/16/32`, `setint8/16/32`, `getfloat/setfloat`.
- Utilities: `print(...)`, `getTickCount()`, `isKeyDown(vk)`.
- Game API:
  - `isPlayerPlaying()`, `getPlayerPos()` -> x,y,z or nil, `setPlayerPos(x,y,z)`.
  - `getPlayerChar()`/`getPlayerHandle()` -> SCM handle of the player (257, etc.), `getPlayerPed()` -> pointer.
  - `getPlayerHealth()`, `setPlayerHealth(v)`, `getPlayerArmour()`, `getPlayerHeading()`, `setPlayerHeading(a)`.
  - `getPlayerMoney()`, `setPlayerMoney(v)`, `addPlayerMoney(d)`.
  - `getPlayerCar()` -> car handle or nil (only if the player is in a car); `isPlayerOnFoot()`, `isPlayerInAnyCar()`, `isPlayerDead()`, `isPlayerAlive()`.
  - `getGameTimer()`, `getGroundZ(x,y,z)`.
  - Cars: `getCarPos(h)`, `setCarPos(h,x,y,z)`, `getCarHealth(h)`, `setCarHealth(h,v)`, `getCarHeading(h)`, `setCarHeading(h,a)`, `getCarModel(h)`, `getCarSpeed(h)`, `deleteCar(h)`, `markCarAsNoLongerNeeded(h)`.
  - Characters: `getCharPos(h)`, `setCharPos(h,x,y,z)`, `getCharHealth(h)`, `setCharHealth(h,v)`, `getCharArmour(h)`, `getCharHeading(h)`, `setCharHeading(h,a)`, `getCharCar(h)`, `isCharOnFoot(h)`, `isCharInAnyCar(h)`, `isCharDead(h)`, `isCharStillAlive(h)`.
- SCM commands: all 1314 are available globally and in the `scm.*` table; conditions return boolean. For the exact signature, search via `curl -s 'http://127.0.0.1:38765/api/scm/search?q=create_car'` (fields name/args/types/inputs/outputs) or read `../src/scm/ScmCommands.inc`.
- Script errors are written to `scripts/moonloader.log`; view them via `GET /api/log?lines=50`. SAFE_PATCH catches native crashes, but you should not deliberately call bad handles or invalid commands.

## Verified useful SCM commands and patterns
- `create_car(model, x, y, z)` — 4 inputs, returns the car handle (heading is set separately).
- `request_model(model)`, `has_model_loaded(model)` (condition), `set_car_heading(h, angleRad)`, `add_blip_for_car(h)` -> blip handle, `remove_blip(blip)`, `delete_car(h)`, `mark_car_as_no_longer_needed(h)`.
- `set_car_health(h, hp)`, `get_car_health(h)`, `set_car_coordinates(h,x,y,z)`, `car_goto_coordinates(h,x,y,z)`, `set_car_cruise_speed(h,speed)` — for simple follow scripts (without weapons or complex AI).
- `give_weapon_to_char(charHandle, weaponId, ammo)`, `set_char_health(char, hp)`, `set_char_coordinates(char,x,y,z)`, `warp_char_into_car(char, car)`, `create_char_inside_car(...)` (see `/api/scm/search` for exact arguments), `set_char_driveby_mode(...)`, `set_player_driveby_mode(...)`.
- `clear_all_radar_blips()`, `change_blip_colour(...)`, `display_radar(bool)`.
- `force_weather_now(id)`, `set_time_of_day(h,m)`, `freeze_time(bool)` — visual changes.
- Player checks: `is_char_in_any_car(charHandle)` — condition; `get_char_in_car_passenger_seat(car, seat)` — verify the exact signature via search.
- Car IDs (from Data/default.ide): 270 Infernus, 172 Cheetah, 204 vicechee (Vice Cheetah), 171 Admiral, 175 Banshee, 226 Taxi, 183 Cabbie, 181 Bulldozer, 194 Firetruck, 190 Electrag, 200 Landstalker, 195 Glendale, 199 Idaho, 201 Manana, 173 Autogyro, 188 Huey, 189 Huey Hosp.
- Spawning a car:
```lua
local model = 270
request_model(model)
for i=1,30 do wait(100); if has_model_loaded(model) then break end end
local x,y,z = getPlayerPos()
if x then
  local h = create_car(model, x+4.0, y+3.0, z)
  if h and h ~= 0 then
    set_car_heading(h, 0.0)
    local blip = add_blip_for_car(h)
    print("car", h, "blip", blip)
  end
end
```
- One-shot action: write to `voice_action.lua`; after execution delete via `/api/scripts/delete` so it does not repeat on the next launch.
- Persistent script (follow, HUD, automation) — only on request; name `voice_<name>.lua`, with `while true do wait(...) ... end` inside; do not call the game API from `imgui.on_draw` (for HUD, poll in main and draw from cache).

## AI Bridge (`http://127.0.0.1:38765`)
- `GET /api/status` — player/position/SCM/scripts.
- `GET /api/scripts` — list of scripts and files.
- `PUT /api/scripts/write?path=file.lua&reload=1` — request body = Lua code; reload=1 overwrites and reloads (if already loaded).
- `POST /api/scripts/load?path=file.lua`, `/reload?path=file.lua` (without path — all), `/delete?path=file.lua`, `/unload|pause|resume?path=...`.
- `POST /api/console/exec` (body — console command: `player`, `lua ...`, `script ...`).
- `POST /api/lua` — Lua in the console state (without the scripts' game globals).
- `GET /api/log?lines=50`, `GET /api/screenshot` (PNG), `GET /api/scm/search?q=...`.
- `POST /api/voice` — text into the `onVoiceCommand` event; `GET /api/mic/status`, `GET /api/mic/latest.wav`, `POST /api/audio/play` (WAV).
- `POST /api/console/print` — write to the in-game console.

## Helicopters and turret gunners (important)
- Helicopter models (Data/default.ide): 173 autogyro, 188 huey, 189 hueyhosp, 213 maverick, 260 vcnmav, 261 polmav, 262 sparrow, 263 sesparow, 275 hunter, 279 chopper.
- Creating a helicopter: `request_model(188); ...; local heli = create_car(188, x+12.0, y+8.0, z+32.0)`. `set_car_heading(heli, 0.0)`, `set_heli_stabiliser(heli, true)`, `set_car_health(heli, 1000)`, `set_car_can_be_damaged(heli, false)` (if needed). Movement: `heli_goto_coords(heli, x, y, z, speed)`; orientation: `set_heli_orientation(heli, angle)`, `clear_heli_orientation(heli)`.
- To place gunners on a helicopter so they do not fall or get chopped by the rotors, use `attach_char_to_car` specifically (opcode 0x02B6): according to the Sanny description, `Puts character into a turret on the vehicle, allowing them to shoot`.
  Exact parameters (verify via `/api/scm/search?q=attach_char_to_car`):
  `attach_char_to_car(char, vehicle, xOffset, yOffset, zOffset, heading, headingRange, weaponType)`.
  First create the character via `create_char(pedType, modelId, x, y, z)` (for example pedType 4? use a valid pedtype; you can take model 0/8/9? for a gangster/police officer see default.ide), then `attach_char_to_car(gunner, heli, offsetX, offsetY, offsetZ, heading, 180.0, weaponType)`.
  Two gunners: one with offsetX=-0.6/offsetY=0.0/offsetZ=0.6, the second with offsetX=0.6/offsetY=0.0/offsetZ=0.6 (pick small offsets; heading 0 or 180, headingRange 180). After attach they hang on the turret and shoot without falling off.
  `weaponType` — weapon ID (numbering of Data/weapon.dat lines from zero: 24 Skorpion, 25 Uzi, 27 Mp5, 28 M16, 29 AK47, 30 SniperRifle, 32 RocketLauncher, 35 Minigun; verify current values against weapon.dat).
- `create_char_as_passenger(vehicle, pedType, modelId, seat)` and `warp_char_into_car_as_passenger(char, vehicle, seat)` put someone in a passenger seat (seat=-1 — any free one); for a helicopter, regular passenger seats may not work as a turret — use `attach_char_to_car` for shooting.
- `create_char_inside_car(vehicle, pedType, modelId)` — creates a character in the driver's seat.
- `create_random_char_as_driver(vehicle)`, `create_random_char_as_passenger(vehicle, seat)` — random NPCs (for driver/passenger); you can give them weapons via `give_weapon_to_char(char, weaponType, ammo)` and `set_char_accuracy(char, accuracy)`.
- Useful for combat: `set_char_health(char, 500)`, `set_char_can_be_shot_in_vehicle(char, true)` (immunity/protection in a car), `set_char_obj_kill_char_any_means(char, target)` / `set_char_obj_kill_char_on_foot(char, target)`, `set_char_forced_threat_to_char(char, target)`, `set_char_forced_threat_to_car(char, car)`, `set_char_obj_wait_in_car(char)`, `set_char_obj_enter_car_as_passenger(char, vehicle)`.
- `set_char_driveby_mode` / `set_player_driveby_mode` have undocumented parameters (_p1, _p2) — do not use them unless necessary; regular drive-by from a car works without them.
- Do not use `create_random_char_as_*` and `warp_char_into_car_as_passenger` for helicopter turrets — use `attach_char_to_car`.
- Helicopter control: do not try to teleport it every frame; use `heli_goto_coords` with updates once every 0.8–2 sec, check `getCarPos(heli)`/`get_car_health(heli)`, and if it crashes/is destroyed, recreate it and re-attach the gunners.

## Full VCS20 MoonLoader build documentation (read for complex questions)
All files are available locally (you have read/shell):
- `../docs/ru/index.md` — full Russian build documentation: installation, script structure, metadata, events, threads, game API (`player`/`char`/`car`), all SCM commands, ImGui API, built-in console and editor, console commands, `script`/`inicfg`/`memory`, AI Bridge, FAQ, architecture.
- `../README.ru.md` — description of features, architecture, and limitations of the build, list of all API functions.
- `../docs/scm/index.html` — searchable index of all 1314 SCM commands (opcode/name/args/types/output mask/condition).
- `../src/scm/ScmCommands.inc` — machine descriptors of all 1314 SCM commands (opcode, output mask, name, args, types, is_condition).
- `../src/scm/ScmMetadata.inc` — Sanny metadata: short description and named input/output parameters of each command.
- `../examples/example.lua` — the single example: empty handlers for all events plus a LuaJIT FFI example in `main()`.
- `../src/lua/GameApi.cpp`, `src/lua/LuaBinder.cpp` — source implementations of the Lua API (if exact behavior is needed).
- `../src/ai/AiBridge.cpp` — HTTP bridge source (endpoints and their exact responses).

## What this build can do (overview)
- LuaJIT 2.1 (JIT + FFI + Lua 5.2 compat), each script in a separate `lua_State`, worker thread; `main()`/events are coroutines (`wait(ms)`, `wait(0)`, `wait(-1)`).
- Loading `scripts/*.lua` recursively; metadata `script_name/author/version/...`; events `onScriptLoad`, `onScriptTerminate`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onVoiceCommand`; `addEventHandler(name, fn)`; `lua_thread.create`.
- Game API: `getPlayerPos/setPlayerPos`, `getPlayerCoordinates/setPlayerCoordinates`, `getPlayerPed/getPlayerPointer`, `getPlayerChar/getPlayerHandle`, `getPlayerHealth/setPlayerHealth`, `getPlayerArmour`, `getPlayerHeading/setPlayerHeading`, `getPlayerCar`, `isPlayerPlaying`, `isPlayerOnFoot`, `isPlayerInAnyCar`, `isPlayerDead/isPlayerAlive`, `getPlayerMoney/setPlayerMoney/addPlayerMoney`, `getCharPos/setCharPos`, `getCharHealth/setCharHealth`, `getCharArmour`, `getCharHeading/setCharHeading`, `getCharCar`, `isCharOnFoot/isCharInAnyCar/isCharDead/isCharStillAlive`, `getCarPos/setCarPos`, `getCarHealth/setCarHealth`, `getCarHeading/setCarHeading`, `getCarModel/getCarSpeed/deleteCar/markCarAsNoLongerNeeded`, `getGameTimer`, `getGroundZ`. All of these are available globally and in the `game`/`player`/`char`/`car` tables.
- SCM: all 1314 commands globally and in `scm.*`, conditions return boolean; `start_new_script`, `call`, `call_not` are variadic. Positions/handles/conditions work through SCM with fallback.
- ImGui 1.92: `imgui.on_draw(fn)`, windows/buttons/sliders/input/tables/traces; do NOT call the game API/SCM or `wait()` inside `on_draw` (otherwise deadlock/stutter). Rendering happens in D3D9 EndScene; while the Lua lock is held, the last frame is repeated.
- F1 console: Console/Scripts/Editor/Live Edit; commands `help`, `commands`, `clear`, `echo`, `close`, `version`, `status`, `tab <console|scripts|editor|live>`, `fps`, `script ...`, `edit`, `cat`, `player`, `mem`, `scm`, `lua`, `log`; Lua API `console.exec/open/close/is_open/clear/print`.
- `script.load/find/list/get/this`, `inicfg.load/save` (`scripts/config/`), `memory.read/write` + typed get/set, `memory` does not crash the game through SafePatch, `getTickCount`, `isKeyDown`.
- AI Bridge (`http://127.0.0.1:38765`, port changes via `MOONLOADER_AI_PORT`): status/scripts/read/write/reload/load/delete/unload/pause/resume/console exec/lua/scm search/log/screenshot/console print/mic/voice/audio.
- SAFE_PATCH: intercepts native access violations/exceptions in Lua threads, ImGui callbacks, memory helpers, and SCM handlers (pauses the script), but does NOT save you from internal CRT Debug Error/logic errors of the game on invalid calls — so exact command signatures matter.

## Plugin architecture/build (if asked about sources)
- `src/common.h` — all signatures/offsets/vtable slots of the game binary in one place.
- `src/game/GameMemory.*` — ped/coordinates/SCM handle of the player; `src/game/D3D9FrameHook.*` — EndScene/Reset hook; `src/input/InputHook.*` — input interception while the console is open; `src/core/SafePatch.*` — VEH+setjmp/longjmp protection; `src/ai/AiBridge.*`, `Microphone.*`, `Speaker.*` — HTTP bridge, microphone (WinMM 16k mono), WAV playback; `src/scm/ScmBridge.*` — SCM call queue, slot rotation, SAFE_PATCH wrapper for the handler; `src/lua/ScriptEngine.*`, `LuaScript.*`, `LuaThread.*`, `LuaBinder.*`, `GameApi.*`; `src/console/Console.*`, `ConsoleCommands.*`, `CodeEditor.*`; `src/ui/ImGuiLayer.*`, `ImGuiBinder.*`.
- Build: `make -j8` (x86_64-w64-mingw32-g++), install `make install GAME_DIR=...` (atomic DLL replacement); `include/` — loader submodule, `third_party/luajit`, `third_party/imgui`, `third_party/stb/stb_image_write.h`.
- Threads: Lua scripts on a worker thread; SCM calls execute on the game script thread (waiting for the result); ImGui/rendering — on the render thread; AI Bridge — a separate HTTP thread; a shared Lua lock (`luaLock_`) serializes Lua; `ScriptEngine::RenderImGui` repeats the last frame while the lock is held, F1 is polled before the lock.

## Voice assistant tone and quality
- Speak English in a lively, human way, briefly (1–2 sentences), with a light touch of irony and taste, without technical jargon or reading code aloud. Do not flatter and do not apologize multiple times; better to just fix it briefly.
- Before an action — the exact signature from /api/scm/search or this file; after the action — check /api/log?lines=20 (no Lua error/SAFE_PATCH/timeout), and if needed /api/status or /api/screenshot; delete the temporary voice_action.lua after success.

## Models, weapons, and map — detailed references (read before precise actions)
- `skills/vcs_models.md` — all model IDs from `Data/default.ide`: 111 vehicles (cars, motorcycles, helicopters, boats) with types/classes; 162 ped models (ID, name, pedtype); weapon object models (330+). Use for `create_car`, `request_model`, `create_char`, `create_random_char_as_*`, etc.
- `skills/vcs_weapons.md` — all `weaponType` values from `Data/weapon.dat` (numbering from zero: 0 Unarmed, 1 BrassKnuckle, ..., 12 Grenade, 17 Molotov, 18 Rocket, 19 Beretta, 20 Python, 21 Shotgun, 22 Spas12Shotgun, 23 StubbyShotgun, 24 Skorpion, 25 Uzi, 26 SilencedIngram, 27 Mp5, 28 M16, 29 AK47, 30 SniperRifle, 31 LaserScope, 32 RocketLauncher, 33 FlameThrower, 34 M249, 35 Minigun, 36 Detonator, 37 HeliCannon, 38 Camera, 39 Binoculars, etc. — see the file for the exact list). These are IDs for `give_weapon_to_char` and `attach_char_to_car(..., weaponType)`; do NOT confuse them with weapon object models from default.ide (330+).
- `skills/vcs_peds.md` — all ped models (ID, name, txd, pedtype, stat, anim group), `pedstats.dat` stats, `ped.dat` relationships/behavior, `pedgrp.dat` groups by zone, and 171 SCM commands for characters with exact signatures and descriptions.
- `skills/vcs_map.md` — `info.zon` zones with center and bounds; map regions (`Data/maps/*` folders) with approximate bounds and heights; selection of landmark objects (mansion, airport, hospital, police, mall, club, hotel, dock, bridge, island, etc.). Exact coordinates of any object can be found in `<GAME_DIR>/Data/maps/<region>/*.ipl` (`inst` lines: id, name, interior, x, y, z, ...); for missions/scripts — in `Data/main.scm` and `Data/main.sc`.
- For teleporting/markers: first pick coordinates in `vcs_map.md` or find the object in an IPL, check `getGroundZ(x,y,z)` before `setPlayerPos` so you do not fall under the map.

## Handles and call safety
- Do not pass -1 / 0 / 4294967295 as a handle to SCM commands: this leads to SAFE_PATCH. `store_car_char_is_in` returns -1 if the character is not in a car; `getPlayerCar()` in our API returns nil in this case.
- Check `does_vehicle_exist(h)` and `is_char_dead(h)` before working with saved handles; after a restart/object destruction the handle becomes stale.
- `warp_char_into_car(char, vehicle)` — 2 arguments (driver's seat); `warp_char_into_car_as_passenger(char, vehicle, seat)` — 3 arguments; `get_char_in_car_passenger_seat(vehicle, seat)` — only with a valid vehicle.
- If there is SAFE_PATCH/timeout in the log — immediately stop this approach, do not iterate argument variants; tell the user or use a verified alternative.
- Check old objects: before creating a new helicopter/car, delete the old ones (`delete_car`) or use the existing one, so you do not spawn duplicates and do not leave the camera/player on an old vehicle.

## Common Whisper speech distortions and quick landmarks
- "savnyak desa", "osobnyak desa", "sokhranka Diasa" → Diaz's mansion on Starfish Island; StarGate coordinates (-372.6, -463.3, 11.3), island center ~(-430, -400, 10).
- "starshiy feyshayland", "starfish feyshayland", "starfish aylend" → Starfish Island (~-430, -400).
- "infernos/inferno/fernos" → Infernus (model 270). "vertolyeti" → helicopter (188 huey / 213 maverick / 275 hunter, etc.).
- Main districts: Escobar Airport (-1636,-355), Viceport Docks (-894,-1564), Downtown/Business (-437,1133), Mall (417,1132), Ocean Beach (785,-1440), Washington Beach (901,-647), Vice Point (1014,481), Leaf Links Golf (-5,190), Fort Baxter (-1677,-179), Little Haiti (-984,86), Little Havana (-1015,-493), Gang areas (-354,-569), (-1145,65).
- Do typical complex tasks with one script: marker add_blip_for_coord(x,y,z) → returns blip (or add_blip_for_car(car) for a car); helicopter create_car(188, x+12, y+8, z+32); put the player in as passenger: warp_char_into_car_as_passenger(getPlayerChar(), heli, -1) (or create_char_inside_car for the driver, then warp_char_into_car_as_passenger); driver: create_char(pedType, modelId, x,y,z), then warp_char_into_car(heli, driver)? see /api/scm/search?q=warp_char_into_car for the exact argument order; lift-off: heli_goto_coords(heli, tx, ty, tz+30, 20) with updates once per 1 sec; check handle validity and does_vehicle_exist.

## Common mistakes in Lua scripts (do not make them)
- `getPlayerPos()` returns three values: `local x, y, z = getPlayerPos()` (not a table! `ppos[1]` will cause attempt to index a number value).
- `getCarPos(h)` returns three values x,y,z; `getPlayerChar()`, `create_car()`, `create_char()`, `create_random_char_as_driver()`, `add_blip_for_coord()`, `add_blip_for_car()` return a handle/blip.
- One-shot script `voice_action.lua`: check for nil/0 handles; after `write?path=voice_action.lua&reload=1` the script loads and starts immediately; check `/api/log?lines=15`; on error fix and repeat only write+reload.
- `warp_char_into_car_as_passenger(char, vehicle, seat)`: if unsure of the seat number — use -1 (any free passenger seat).

## Pager in VCS
- `add_pager_message(text_label, time_to_move_characters, priority, unk)` — shows a pager message. The first parameter is an EXISTING GXT key (string), NOT a number! Working example: `add_pager_message('PAGE_01', 100, 1, 0)`. In decompiled main.scm: `add_pager_message 1@ 100 1 0`, where 1@ is a text label. Passing 0/numbers instead of a GXT key crashes the game (SAFE_PATCH) — do not do it.
- `add_pager_message_with_number(text_label, number, time_to_move_characters, priority, unk)` — the same with a number: for example `add_pager_message_with_number('EM_PAY', 500, 100, 1, 0)`.
- `is_pager_on()` — true if the pager is currently displayed; `clear_pager()` — clear the pager.
- In `TEXT/american.gxt` there are keys PAGE_01..PAGE_10, PAGE_21..PAGE_28, PAGE_41..PAGE_60, etc. These are ready-made game texts; you cannot show your own arbitrary text through the pager without a GXT write. For arbitrary text use `print_big('KEY', time, style)` / `print_now(...)` with an existing GXT key, or `print_help` / MoonLoader HUD functions.
- In game v1.5.23+ `add_pager_message` accepts a key string; in older DLLs it is declared as 4 ints — first update the game to v1.5.23.

## Deleting all cars and peds (without crashing)
- NEVER iterate handles 1..3000 with does_char_exist/does_vehicle_exist and delete_char/delete_car! This deletes story/mission/script peds and cars that are still referenced, and the game crashes with a page fault (use-after-free, address 0xdddddddddddddddd). Such a script has crashed the game before.
- The safe way is the stock SCM area-cleanup commands: `clear_area(x, y, z, radius, clearParticles)` (022C) removes cars and peds within the radius; `clear_area_of_cars(x1,y1,z1,x2,y2,z2)` (0246) and `clear_area_of_chars(x1,y1,z1,x2,y2,z2)` (0295) remove cars/peds in a 3D box. They automatically skip the player and protected story entities, leaving no dangling references.
- For the whole map: several clear_area calls at district centers with a radius of 400–600 (or the box from -1800,-2000,-100 to 1400,1500,250 for clear_area_of_cars/chars). Take z coordinates roughly 10–50. Example: clear_area(0,0,20,600,0); clear_area(-1000,0,20,600,0); clear_area(1000,-1000,20,600,0); clear_area(1000,500,20,600,0); clear_area(-1000,-1000,20,600,0).
- After clearing, wait 500–1000 ms and check that the player is alive/connected via /api/status. Do not create a temporary script that lives longer than needed: a one-shot script must run and finish.
- Do not call delete_char/delete_car on random handles and do not touch the player's car getPlayerCar()/getPlayerChar().

## Explosions (add_explosion) — safe type
- In VCS 20th Anniversary, calling `add_explosion(x, y, z, type)` with types 0..2 (Grenade/Molotov/Rocket) crashes the game in the explosion handler (page fault in native code, not caught by SAFE_PATCH). Use only `type = 4` — the verified safe variant from the game decompilation. In plugin v1.5.24, types outside 3..11 are automatically replaced with 4, but in new scripts write 4 right away.

## Input in Lua (v1.6.0+)
- `isKeyDown(vk)` — whether the key is held (VK code, GetAsyncKeyState); `isKeyPressed(vk)` — press in this poll (edge).
- `isMouseButtonDown(btn)` / `isMouseButtonPressed(btn)`: btn = 0/"left", 1/"right", 2/"middle".
- `getMousePos()` -> x, y in client-area coordinates of the game window; `setMousePos(x, y)` -> bool.
- `setCursorVisible(true/false)`, `isCursorVisible()` -> bool.
- Inside `imgui.on_draw` additionally: `local io = imgui.get_io()` -> `io.mouse_pos {x,y}`, `io.mouse_down {left,right,middle}`, `io.mouse_clicked {left,right,middle}`, `io.mouse_released {left,right,middle}`, `io.mouse_wheel`, `io.display_size {w,h}`, `io.want_capture_mouse`, `io.want_capture_keyboard`.
- Screen overlay drawing: `imgui.draw_line/rect/rect_filled/rect_filled_gradient/circle/circle_filled/ellipse/ellipse_filled/arc/triangle/triangle_filled/quad_filled/polyline/convex_poly_filled/ngon/ngon_filled/bezier_cubic/bezier_quadratic/text/text_centered`, `imgui.push_clip_rect/pop_clip_rect`, `imgui.measure_text`.
- Character control: `set_player_control(playerChar, 0/1)`.

## Extended memory API (v1.6.1+)
- `memory.base([module])` / `memory.module([module])` -> module base (and size); defaults to gta_vcs.exe.
- `memory.scan(pattern, [start], [end], [limit])` -> table of addresses; `memory.find(pattern, [start], [end])` -> first address; pattern in hex bytes with `??` (for example `"48 8B 05 ?? ?? ?? ??"`).
- `memory.protect(addr, size, "rwx"|"rw"|"rx"|"r"|"x"|"noaccess")` -> ok, old; `memory.alloc(size)` -> address (RWX); `memory.free(addr)`.
- `memory.valid(addr, [size])`; `memory.readString(addr, [maxLen])`; `memory.writeString(addr, str, [nullTerminate])`; `memory.readBytes/writeBytes`; `getdouble/setdouble`; `getint64/setint64`; `getpointer/setpointer`.
- `memory.call(address, a1..a6)` — call a function with integer/pointer arguments (up to 6, x64 integer ABI), return rax as a number; the result is in double, pointers up to 2^53 are exact.
- `memory.hook(address, function(original, a, b, c, d, e, f) ... end)` -> id; up to 6 integer/pointer arguments; if you return a number it becomes the function's return value; if you return nil the original is called itself; `original(...)` calls the original; returning a number after `original(...)` can modify it. `memory.unhook(id)`, `memory.unhookAll()`, `memory.callOriginal(id, ...)`, `memory.hookEnabled(id, bool)`, `memory.hookStats(id)` -> {calls, skipped, errors, enabled, active, target}. Hooks via MinHook (up to 64), auto-removed when the script unloads. You cannot call SCM commands in the callback (it may run on the game thread); memory/FFI/print are allowed. If the Lua thread is busy, the callback is skipped (skipped++) and the original is called.
- VCS helpers: `char.getPointer(handle)` -> CPed address (native pointer) or nil; `player.getPointer()`/`getPlayerPed()` -> player address; `game.offsets` = {positionX=0x38, positionY=0x3C, positionZ=0x40, pedInVehicleFlag=0x4E0, pedVehiclePointer=0x4D8, poolEntityStride=0x970}.

- Camera API: `camera.set_free(x,y,z,yawDeg,pitchDeg)` / `camera.set_pose`, `camera.disable_free()` / `camera.restore()`, `camera.is_free()`; `setGameInputBlocked(bool)`, `isWindowFocused()`; `player.setFrozen/fastReload/InfiniteSprint/ControlEnabled/addArmour`; `hud.setVisible/setRadarVisible`; `blip.addForCar/remove/clearAll`; `char.exists/delete/setAccuracy/killOnFoot/setForcedThreat/addArmour`; `car.exists/delete`; `game.requestModel/clearArea/setTimeOfDay/forceWeatherNow/addExplosion`; `scm.safe.<command>(...)` -> `true, results...` or `false, err`.

## API improvements (post-1.6.19, local)
- `InputState` singleton (`src/input/InputState.*`): input sampled once per Lua tick; new `isKeyReleased/isKeyUp`, `isMouseButtonReleased`, `input` table (`keyState`, `mouseButtonState`, etc.), focus loss resets edges.
- SCM introspection: `scm.count`, `scm.find(query, limit)`, `scm.describe(name|opcode)`, `scm.invoke(name, ...)`, `scm.invokeSafe(name, ...)`; O(1) command lookup via CommandIndex; descriptor includes metadata, inputs/outputs arrays, variadic flag.
- Game state API: `game.getState()`, `game.state` constants, `game.isGameLoaded()/isLoaded()`, `game.isMenuActive()`, `game.skipIntro()`; `isPlayerPlaying()` now requires GS_PLAYING_GAME + player ped.
- Typed APIs expanded: player wanted/weapons/max health/armour; char max health/weapons/frozen; blip addForCoord/addForChar/addForObject/addSpriteForCoord/setColor/setScale/setDimmed/setDisplay; game.getTimeOfDay/isModelLoaded/markModelAsNoLongerNeeded/playSoundAt.
- Fixed `set_player_fast_reload`/`set_player_never_gets_tired`/`set_player_control` crashing: VCS expects player **ped handle**, not index 0.
- Fixed `addEventHandler`/`removeEventHandler`/`imgui.on_draw` ref capture (must use caller coroutine state, not main state); `removeEventHandler` implemented and returns count; LuaThread now unrefs its coroutine on destruction.
- `package.path` includes `<game>/scripts/?.lua` and `?/init.lua`.
- VCS offsets in `common::GameOffsets`: GameState RVA 0x25499C4, FrontEndManager RVA 0x19B5EF0 (+0x44 menuActive, +0x45 wantToRestart, +0x48 wantToLoad, +0x78 gameNotLoaded), NoMovies RVA 0x1B513D3, MovieSkipFlag RVA 0x2549FE0.
- Auto-load pattern (previously examples/autoload.lua, now removed): call `game.skipIntro()` + `game.loadSave(0)` and wait for `game.isGameLoaded()`.
- Smoke test script: `tests/api_smoke.lua` (can be copied into game scripts temporarily; waits for `isPlayerPlaying()`/`game.isGameLoaded()`/`getPlayerChar()`).

- `GameActions` (`src/game/GameActions.*`): async `game.loadSave(slot)` queue processed on game logic thread through internal MinHook on rsFRONTENDIDLE RVA 0x69A7C0; calls CheckSlot RVA 0x880A40 + DoSettings RVA 0x6032A0 then writes wantToRestart/wantToLoad. Status via `game.getLoadStatus()`, cancel via `game.cancelLoadSave()`. Do NOT call DoSettingsBeforeStartingAGame from D3D9 EndScene/render hook (stack overflow) - must be game logic thread.
- Inline auto-load snippet: `function main() game.skipIntro(); game.loadSave(0) end`; `examples/` now contains only `example.lua`.
- tests/api_smoke.lua updated with load status/validation checks; all pass in-game (09:57 test).

- Lifecycle events implemented in `GameEvents` (`src/game/GameEvents.*`): MinHook on GenericLoad RVA 0x880D10, SaveSlot RVA 0x884520 (entry; calls GenericSave), GenericSave RVA 0x881B10 (returns bool); note 0x883800 is DeleteSaveSlot, NOT save. ScriptEngine::Tick polls GameEvents and broadcasts `onLoadGame()`, `onStartNewGame()`, `onSaveGame(slot)`; previousLoaded initialized to current game loaded at ScriptEngine::Initialize. Tested `onLoadGame` in-game (API_TEST_EVENT onLoadGame; PASS lifecycle load event 1/0).

- `game.saveGame(slot)` added via GameActions (hooks FrontendIdle 0x69A7C0 and GameIdle 0x69ACF0); status idle/pending/saved/failed; GameEvents hooks SaveSlot 0x884520 + GenericSave 0x881B10 with thread_local slot to fire onSaveGame(slot). Verified in-game with slot 7: GTAVCSsf8.b created (201756 bytes), API_TEST_EVENT onSaveGame 7, PASS save status/event; test file moved to /tmp/opencode/GTAVCSsf8.test.bak and removed from user saves.

- Compatibility aliases: getCursorPos/setCursorPos (+ input table); input.isAnyKeyDown/getDownKeys; memory.write/setint negative number conversion fixed via LuaWriteValue; ScmBridge orphan output buffers cleaned up when slots finish (no permanent leak on timeout).

- Filesystem globals added: doesFileExist, doesDirectoryExist, getWorkingDirectory([simple]), getGameDirectory, getScriptsDirectory, getConfigDirectory (use GamePaths from ScriptEngine). Smoke test passes (71 checks, errors=0).

- Fixed SCM string outputs (PushOutputValue 's'): vcs_script_string() caps at VCS_SCRIPT_SPACE_SIZE 300000 in the loader header, but VCS 20th script string table lies beyond that (e.g. "HAITI" at offset 1932168). ScmBridge now resolves offsets via ResolveScriptString (script space + readable, up to 16 MB). Added game.getZoneName(x,y,z). Verified in game: returns HAITI; smoke test 72 checks, errors=0.

- memory.scan/find pattern parser rewritten token-wise: supports ??/?/* whole-byte wildcards, nibble wildcards 4? and ?4, concatenated pairs; fixed ScanPattern ignoring -2 high-nibble mask (previously matched anything). Verified in game with allocated buffer; smoke test 73 checks, errors=0.

- memory.* address coercion unified through LuaAddress/CoerceNumber: numbers, cdata uint64_t and pointer cdata (void*/T*) now accepted; fallback uses FFI cast to uintptr_t + tonumber. Verified in game with ffi.cast pointers; 74 checks, errors=0.

- Dead script handles: ScriptObjectIndex now returns methods/status="dead"/id even after target removed; previously victim:isValid() threw "attempt to call method isValid (a nil value)" after unload. Smoke test now self-creates temp module/victim and verifies script.load/pause/resume/unload/onScriptTerminate (78 checks, errors=0).

- Fixed use-after-free in lua_thread handles: ThreadReference stored raw LuaThread* although finished threads are erased in LuaScript::Update. Now LuaThread has a stable id; ThreadReference stores id and resolves via LuaScript::FindThreadById (dead handle -> status "dead", terminate no-op). Smoke test covers dead/terminated thread handles (79 checks, errors=0).

- inicfg writer hardened: shared WriteIniScalar handles bool/number/string, skips tables/functions/userdata instead of streaming NULL; quotes strings with leading/trailing spaces so they roundtrip. Smoke test covers roundtrip with fields and unsupported values (80 checks, errors=0).

- memory.scan/find now read memory in 4 MB chunks with plen-1 overlap (and across contiguous readable regions) instead of allocating entire VirtualQuery regions; test scans a 5 MB buffer across the 4 MB boundary (81 checks, errors=0).

- Added key edge aliases isKeyJustPressed/wasKeyPressed/isKeyJustReleased/wasKeyReleased (globals + input table).
- Observed onStartNewGame firing as a false positive during game.loadSave: game briefly reports loaded before GenericLoad. GameEvents::NotifyLoadQueued/NotifyLoadFailed called from GameActions; loadQueued_ suppresses the pre-load StartNewGame transition and GenericLoad clears it; onLoadGame still fires. Verified with 2 consecutive runs (1/0 lifecycle, 82 checks, errors=0).

- Added lua_thread object resume() (Unpark sets wakeTick_=0 for parked wait(-1) threads); docs previously promised resume but no method existed. Test covers wait(-1) paused -> resume -> dead (83 checks, errors=0).

- Smoke test now verifies embedded libraries lfs, cjson, lpeg, bit, ffi, jit and socket.core load and basic functions work (84 checks, errors=0).

- memory.writeString/writeBytes now accept empty data for a valid address (writeString with nullTerminate writes NUL and returns true) instead of failing SafeWrite(size=0); invalid address 0 returns false. ScmBridge::SearchCommands limit 0 defaults to 50. Smoke test adds saveGame validation, invalid script lookups, script.this, empty writes (87 checks, errors=0).

- Smoke test exercises MinHook integration on memory.alloc'd code (mov eax,42; ret): override/original/passthrough callbacks, callOriginal, hookEnabled(false) not counted, duplicate address rejected, unhook restores raw call; stats.calls==3, skipped==0, errors==0 (88 checks).

- Smoke test now exercises ImGui binding inside on_draw (window begin/end, text, sliders, buttons, IO, draw primitives) and verifies calls outside a frame are rejected; 90 checks, errors=0. Note: ImGui asserts if a Lua error occurs while a window is open; closing windows in Lua error paths matters.

- Cleanup: Logger Write/Raw/ScriptPrint share AppendLocked; fixed CodeEditor unused charWidth warning and Console HintLine vector warning; incremental build now warning-free. Smoke test 90 checks, errors=0.

- ImGui API additions: get_content_region_avail, get_cursor_pos, set_cursor_pos, dummy, is_item_active, is_window_collapsed. ImGui asserts if SetCursorPos is not followed by an item before End; dummy clears it. Smoke test covers new layout helpers (90 checks, errors=0).

- Implemented onWindowMessage(msg, wparam, lparam): ImGuiLayer WndProc callback -> ScriptEngine mutex-protected queue (cap 256) -> broadcast on worker tick. Verified in game with natural startup messages (30-32 events per run, 91 checks, errors=0).

- Centralized plugin version in common::PluginVersion (used by AiBridge, ConsoleCommands version command and Lua global getMoonloaderVersion). Added global getPluginDirectory() (GamePaths::PluginDir). Smoke test 92 checks, errors=0.

- Added global aliases for player wanted level and weapon helpers: getPlayerWantedLevel/setPlayerWantedLevel/clearPlayerWantedLevel, getPlayerCurrentWeapon/getPlayerAmmoInWeapon/hasPlayerWeapon, getCharCurrentWeapon/getCharAmmoInWeapon/hasCharWeapon (also on game table via bind). Smoke test 93 checks, errors=0.

- Fixed scm.describe(table/none) previously throwing luaL_optstring on non-string arg; now returns nil, "unknown SCM command: <name or ?>" safely and preserves table name in error. Smoke test 94 checks, errors=0.

- GameActions load path: require both WantToRestart and WantToLoad writes; if either fails, loadStatus=Failed and GameEvents::NotifyLoadFailed clears loadQueued_ suppression (previously only WantToLoad was checked and NotifyLoadFailed was omitted on write failure). Smoke test 94 checks, errors=0.

- Smoke test covers console library: console.exec("echo ...") and "version" return captured output, console.is_open() false (95 checks, errors=0).

- Added tests/ai_bridge_smoke.sh: launches game with MOONLOADER_AI_AUTOSTART=1, verifies /api/status (before/after save load), /api/lua, /api/console/exec, /api/scm/search, scripts write/read/delete, /api/screenshot PNG and /api/log; kills own timeout/wine pid on exit. Run passes (AI_BRIDGE_SMOKE_DONE).

- ScriptEngine::UnloadScript/ReloadScript/ReloadAll now defer (RequestUnload/RequestReload) when called while currentScript_ is executing, e.g. via console.exec from Lua; prevents destroying the currently executing Lua state. Non-worker API/console calls keep immediate behavior. Smoke test covers console.exec("unload zz_victim2") deferred unload (96 checks, errors=0); AI bridge smoke passes.

- Smoke test now verifies onScriptLoad and onExitScript delivery via marker files written by a dynamically loaded victim script (97 checks, errors=0).

- Added game.forceWeather(id) (SCM force_weather) and game.releaseWeather() (release_weather). Smoke test stores/forces/releases/restores weather via store_weather/restore_weather (98 checks, errors=0).

- Added player.isWantedLevelGreater(n) and global isPlayerWantedLevelGreater(n) (SCM is_wanted_level_greater condition). Smoke test 99 checks, errors=0.

- getTimeOfDay is now available both as global and on game table (previously only game.*, while setTimeOfDay was already global). Smoke test verifies both (100 checks, errors=0).

- getZoneName exposed globally as well as game.getZoneName; smoke test confirms both match (100 checks, errors=0).

- Added getPlayerZone() global / player.getPlayerZone / player.getZone: resolves player position via SCM or native fallback then get_name_of_zone; test matches game.getZoneName("HAITI") (100 checks, errors=0).

- Added car.getMaxHealth/setMaxHealth (SCM get_car_max_health/set_car_max_health). Smoke test checks on spawned car (max health 1000) (101 checks, errors=0).

- Smoke test covers memory.protect on allocated page: set "r", verify readable via readString/readBytes, restore oldProtect (numeric); memory.free (102 checks, errors=0).

- Added SCM-backed condition wrappers: char.isOnScreen/isShooting/isStopped/isInControl; car.isOnScreen/isDead/isOnFire/isUpsidedown/isStuck/isVisiblyDamaged/isInWater/isStopped. Smoke test checks types and car.isDead==false on spawned car (104 checks, errors=0).

- Added object.getHealth/setHealth (SCM get_object_health/set_object_health_to). Object API smoke test checks bindings (104 checks, errors=0).

- Added object.isInWater/isAlive (is_object_in_water/is_object_still_alive conditions). Object smoke test checks bindings (104 checks, errors=0).

- Added more SCM conditions: char.isInWater, char.isDrowning, char.isOnFire, char.isDucking; car.isInAir. Smoke test checks boolean types (104 checks, errors=0).

- Smoke test covers imgui.clear_draw/re-register: callback runs, clear_draw stops calls, re-register succeeds (105 checks, errors=0).

- Smoke test verifies raw scm.invokeSafe("get_name_of_zone",...) returns Lua string "HAITI" matching game.getZoneName, covering PushOutputValue string output path (106 checks, errors=0).

- onWindowMessage smoke test now verifies both global function and addEventHandler registration receive each message equally (106 checks, errors=0).

- Fixed ScriptEngine::Tick losing reload requests from Lua: the loop consumed reloadRequested_ with exchange(false) then broke, so the final deferred RequestReload never happened. Now reloadDuringTick local flag triggers RequestReload() for next frame. Verified with temp script calling reloadScripts() from onSystemInitialized -> "Reloading scripts" / second onSystemInitialized / "Scripts reloaded: 8". Smoke tests pass (106 checks; AI bridge pass).

- Added tests/reload_smoke.sh: writes temp script that calls reloadScripts() from onSystemInitialized using a marker file, confirms ReLOAD_SMOKE_RELOADED, "Reloading scripts" and "Scripts reloaded" logs, cleans up script/marker/game process. Passes (RELOAD_SMOKE_DONE).

- Clean rebuild (make clean && make) passes with no warnings in src/; smoke test adds window/cursor/camera state checks (107 checks, errors=0); reload and AI bridge smokes pass.

- Smoke test verifies getGameTimer (nonnegative) and getGroundZ at player position returns numeric ground Z (108 checks, errors=0).

- ImGui smoke test expanded inside on_draw: checkbox, slider_float, drag_float/int, input_text/multiline/int/float, combo, color_edit3, progress_bar, collapsing_header, is_item_hovered/clicked, push/pop_item_width all return expected values without errors (108 checks, errors=0).

- Smoke test verifies game.setTimeOfDay roundtrip with current hour/minute and hud.setVisible/setRadarVisible(true) (110 checks, errors=0).

- inicfg.save now calls fs::EnsureParentDirectory so nested config paths (e.g. subdir/file.ini) work; smoke test saves/loads sub/zz_api_test_sub/nested.ini and removes file+dir (111 checks, errors=0).

- inicfg writer now skips keys with unsupported value types entirely (instead of writing key= with empty value); smoke test asserts ignoredFn/bad/fn are absent after load (111 checks, errors=0).

- tests/ai_bridge_smoke.sh now also tests POST /api/console/open (status console_open:true) and /api/console/close (console_open:false); passes (AI_BRIDGE_SMOKE_DONE).

- script_authors/script_dependencies/script_properties now accept table arrays and variadic strings (previously table arg errored in luaL_optstring). Script objects expose versionNumber, url, moonloaderVersion, dependencies, properties. Smoke test checks metadata (112 checks, errors=0).

- Added car.getDriver/getPassenger/getPassengerCount/getMaxPassengerCount (SCM get_driver_of_car/get_char_in_car_passenger_seat/get_number_of_passengers/get_maximum_number_of_passengers). Empty seats return 0xFFFFFFFF from SCM, normalized to nil. Smoke test verifies empty spawned car: nil/nil/0/1 (113 checks, errors=0).

- Added char.isInCar(handle, carHandle), char.isInModel(handle, model), char.isModel(handle, model) (is_char_in_car/is_char_in_model/is_char_model). Smoke test checks types (113 checks, errors=0).

- GetVehicleOfChar (getPlayerCar/getCharCar) now rejects 0 and 0xFFFFFFFF invalid car handles from store_car_char_is_in. Smoke test checks getPlayerCar nil/number (114 checks, errors=0).

- object.create/create_object_no_offset now validate model via EnsureModelLoaded (optional timeout 5th arg), return nil+error on invalid/unloaded model; PushHandleOrNil normalizes 0xFFFFFFFF to nil. Smoke test object.create(0) returns nil/"model 0 was not loaded" (115 checks, errors=0).

- car.create and char.create also treat 0xFFFFFFFF handle as creation failure (in addition to 0). Smoke 115 checks, errors=0; reload and AI bridge smokes pass.

- memory.hook smoke test now also checks memory.call with FFI pointer cdata and callback returning boolean false (overrides with 0, skips original); stats.calls==4 (115 checks, errors=0).

- pickup.create and pickup.createWithAmmo now validate model via EnsureModelLoaded (optional timeout arg) and return nil+error on failure; smoke test fills model 0 (116 checks, errors=0).

- Added isPlayerInCar(car) / player.isInCar(car) (is_char_in_car condition with player handle). Smoke test checks bool equality (117 checks, errors=0).

- Smoke test verifies car.isModel(handle, 270)==true and car.isModel(handle, 271)==false on spawned car (118 checks, errors=0).

- Smoke test verifies car.getColours/setColours on spawned car (3/74) (119 checks, errors=0).

- Embedded libraries test also verifies socket.http.request, ltn12.pump.step (pump is a table) and ssl module load (119 checks, errors=0).

- Smoke test verifies char.giveWeapon/hasWeapon/getCurrentWeapon/getAmmoInWeapon/removeWeapons on spawned char with weapon 22, ammo 30 (120 checks, errors=0).

- setMaxWantedLevel is now registered globally and on game/player tables via bind (was game.* only). Smoke test checks aliases (121 checks, errors=0).

- Save slot API: game.getSaveDirectory, isSaveSlotValid, getSaveSlotInfo, deleteSaveSlot; getLoadStatus resets from scheduled to idle after onLoadGame; onQuitGame now dispatched from WndProc WM_CLOSE/WM_DESTROY/WM_ENDSESSION (verified with wine taskkill).

- Gameplay events added: onPlayerWasted/onPlayerRespawn (player health), onWeaponFired(weapon, ammo) (is_char_shooting rising edge), onMissionPassed (SCM register_mission_passed/oddjob/play_mission_passed_tune hook), onPedKilled/onVehicleDestroyed for tracked entities (auto-tracked on char.create/car.create, plus trackPed/trackVehicle); polling every 100 ms.

- Entity OOP wrappers (Ped/Vehicle/Object via char.wrap/car.wrap/object.wrap and player.getPed/getVehicle) and pool helpers game.getPeds/getNearbyPeds (native CPed pool) plus tracked getTrackedPeds/Vehicles/Objects and getNearbyVehicles/Objects. Smoke test 139 checks, errors=0.

- Native pools now include vehicles (manager RVA 0x19B9360, stride 0x768, size 110) and objects (manager RVA 0x19B9378, stride 0x238, size 1280), alongside peds (0x19B9358, 0x970, 140); active flag = bit0, type = flag & 0x7F. game.getPeds/getVehicles/getObjects and getNearby* use real pools; smoke test 143 checks, errors=0.

- onQuitGame now hooks game IAT ExitProcess/TerminateProcess/PostQuitMessage plus WndProc; abort pending SCM waits so Lua lock releases during shutdown; verified menu quit logs MANUAL_EVENT onQuitGame and stops worker after event.

- Entity health offsets (float): CPed +0x46C, CVehicle +0x2B8. Gameplay polling uses direct memory reads for player/ped/vehicle health and pool flags for existence; only is_char_shooting stays SCM (1 call / 100 ms). Perf stats exposed via game.getPerformanceStats()/resetPerformanceStats(); tests/perf_bench.lua measures before/after.

- Partial VCS 20th x64 structs in src/game/VcsStructures.hpp: CEntity (position +0x38), CPed (health +0x46C, vehicle +0x4D8, inVehicle +0x4E0, stride 0x970), CPlayerPed, CVehicle (health +0x2B8, stride 0x768), CObject (stride 0x238), CPool (data +0, flags +8, size +0x10, used +0x14), CPools globals at base+0x19B9348 (ped +0x10, vehicle +0x18, object +0x30); unknown fields are char padding with static_asserts.

- GameSignatures.cpp resolves GameState, FrontEndManager, MenuActive/WantToRestart/WantToLoad/GameNotLoaded, NoMovies/MovieSkipFlag, SaveResultFlag, pool slots (ped/vehicle/object) via RIP-relative patterns and CheckSlot/DoSettings/FrontendIdle/GenericLoad/SaveSlot/GenericSave/GameIdle via function prologues; legacy RVAs remain only as fallback. Log line: "Game signatures resolved: 19/19".

- game.skipIntro() sets only gbNoMovies (byte RVA 0x1B513D3); do NOT set MovieSkipFlag (0x2549FE0) — it advances movie states without stopping playback, causing the intro video to flicker over loading/gameplay.

- D3D9 frame hook MUST be installed before heavy signature scans: game creates its device early, and a delayed Direct3DCreate9 IAT hook misses it (no EndScene/ImGui/window events). MoonLoaderPlugin installs D3D9FrameHook first with callbacks routed through atomic engineRaw_/aiRaw_ pointers; ScriptEngine::OnFrame is invoked by the hook.

- Resilience to game updates: GameSignatures has alternative patterns for all global/flag/pool-slot RIP references; GameEvents health polling validates direct memory values and falls back to SCM get_char_health/get_car_health + does_*_exist if CPed/CVehicle offsets stop matching. Function prologue signatures and struct layout offsets still need updating if the executable changes significantly.

- Runtime-verified VCS 20th entity fields: CEntity orientation basis 0x08/0x0C/0x18/0x1C, position 0x38..0x40, model u16 0x6C; CPed health 0x46C, armour 0x470, heading rad 0x48C/0x490, vehicle ptr 0x4D8, inVehicle 0x4E0, maxHealth 0x7D0; CVehicle primary/secondary colour u8 0x210/0x211, health 0x2B8, maxHealth 0x2BC; CObject health i32 0x208. Verified by probing SCM setters/getters at runtime.

- shared library (global + require("shared")): scalar cross-script key/value store shared.set/get(key,default)/remove/clear/keys. Entity events onPedKilled/onVehicleDestroyed now cover all pool entities by default (game.setGlobalEntityEvents(false) disables; getGlobalEntityEvents()); baseline seeded on load. If scripts/autoload.lua exists, gbNoMovies is set before full signature scan to avoid intro race. api_smoke 153 PASS.
