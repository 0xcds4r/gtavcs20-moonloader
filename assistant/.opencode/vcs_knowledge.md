# GTA Vice City Stories 20th Anniversary Edition + MoonLoader — база знаний голосового ИИ

## Игра
- GTA Vice City Stories (VCS), действие в Вайс-Сити 1984 года, главный герой — Виктор Вэнс (Victor Vance). Версия 20th Anniversary Edition на PC (x64), рендер D3D9.
- Открытый мир: районы Vice City (Downtown, Little Haiti, Little Havana, Viceport, Washington Beach, Ocean Beach, Vice Point, Prawn Island, Starfish Island, Leaf Links, Escobar International Airport, Fort Baxter), Empire Building (бизнес-империя), миссии, побочные задания.
- Управление на PC — стандартное для GTA (WASD/стрелки, мышь, Enter/F — сесть в машину/выйти, пробел — ручник, ЛКМ — огонь, Tab — карта/телефон и т.д.). Не выдумывай нестандартные клавиши, если не уверен.

## MoonLoader API (наш плагин)
- Скрипты лежат в `<game>/scripts/*.lua` (рекурсивно), каждый скрипт в своём `lua_State` (LuaJIT 2.1 + FFI).
- Структура:
```lua
script_name("Имя")
script_author("Автор")
script_version("1.0")

function main()
    while true do
        wait(500)
        -- код
    end
end
```
- `wait(ms)` — пауза корутины; `wait(0)` — следующий кадр; `wait(-1)` — припарковать навсегда.
- `main()` и обработчики событий — корутины, `wait` можно. В `imgui.on_draw` нельзя `wait` и нельзя вызывать игровое API/SCM.
- События: `onScriptLoad`, `onScriptTerminate`, `onSystemInitialized`, `onScriptMessage`, `onExitScript`, `onQuitGame`, `onVoiceCommand(text)`; можно `addEventHandler(name, fn)`.
- Потоки: `lua_thread.create(fn, ...)`, у потока `status()`, `terminate()`.
- Метаданные: `script_name`, `script_author`, `script_version`, `script_description` и др.
- Конфиг: `inicfg.load(defaultTable, "file.ini")`, `inicfg.save(tbl, "file.ini")` (файлы в `scripts/config/`).
- Память: `memory.read(addr, size)`, `memory.write(addr, val, size, unprotect)`, `getint8/16/32`, `setint8/16/32`, `getfloat/setfloat`.
- Утилиты: `print(...)`, `getTickCount()`, `isKeyDown(vk)`.
- Игровой API:
  - `isPlayerPlaying()`, `getPlayerPos()` -> x,y,z или nil, `setPlayerPos(x,y,z)`.
  - `getPlayerChar()`/`getPlayerHandle()` -> SCM-хендл игрока (257 и т.п.), `getPlayerPed()` -> указатель.
  - `getPlayerHealth()`, `setPlayerHealth(v)`, `getPlayerArmour()`, `getPlayerHeading()`, `setPlayerHeading(a)`.
  - `getPlayerMoney()`, `setPlayerMoney(v)`, `addPlayerMoney(d)`.
  - `getPlayerCar()` -> хендл машины или nil (только если игрок в машине); `isPlayerOnFoot()`, `isPlayerInAnyCar()`, `isPlayerDead()`, `isPlayerAlive()`.
  - `getGameTimer()`, `getGroundZ(x,y,z)`.
  - Машины: `getCarPos(h)`, `setCarPos(h,x,y,z)`, `getCarHealth(h)`, `setCarHealth(h,v)`, `getCarHeading(h)`, `setCarHeading(h,a)`, `getCarModel(h)`, `getCarSpeed(h)`, `deleteCar(h)`, `markCarAsNoLongerNeeded(h)`.
  - Персонажи: `getCharPos(h)`, `setCharPos(h,x,y,z)`, `getCharHealth(h)`, `setCharHealth(h,v)`, `getCharArmour(h)`, `getCharHeading(h)`, `setCharHeading(h,a)`, `getCharCar(h)`, `isCharOnFoot(h)`, `isCharInAnyCar(h)`, `isCharDead(h)`, `isCharStillAlive(h)`.
- SCM-команды: все 1314 доступны глобально и в таблице `scm.*`; условия возвращают boolean. Для точной сигнатуры ищи через `curl -s 'http://127.0.0.1:38765/api/scm/search?q=create_car'` (поля name/args/types/inputs/outputs) или читай `../src/scm/ScmCommands.inc`.
- Ошибки скриптов пишутся в `scripts/moonloader.log`; просмотр через `GET /api/log?lines=50`. SAFE_PATCH ловит нативные падения, но не надо специально вызывать плохие хендлы/неверные команды.

## Проверенные полезные SCM-команды и паттерны
- `create_car(model, x, y, z)` — 4 входа, возвращает хендл машины (heading задаётся отдельно).
- `request_model(model)`, `has_model_loaded(model)` (условие), `set_car_heading(h, angleRad)`, `add_blip_for_car(h)` -> хендл блипа, `remove_blip(blip)`, `delete_car(h)`, `mark_car_as_no_longer_needed(h)`.
- `set_car_health(h, hp)`, `get_car_health(h)`, `set_car_coordinates(h,x,y,z)`, `car_goto_coordinates(h,x,y,z)`, `set_car_cruise_speed(h,speed)` — для простых follow-скриптов (без оружия и сложного AI).
- `give_weapon_to_char(charHandle, weaponId, ammo)`, `set_char_health(char, hp)`, `set_char_coordinates(char,x,y,z)`, `warp_char_into_car(char, car)`, `create_char_inside_car(...)` (точные аргументы смотри в `/api/scm/search`), `set_char_driveby_mode(...)`, `set_player_driveby_mode(...)`.
- `clear_all_radar_blips()`, `change_blip_colour(...)`, `display_radar(bool)`.
- `force_weather_now(id)`, `set_time_of_day(h,m)`, `freeze_time(bool)` — визуальные изменения.
- Проверка игрока: `is_char_in_any_car(charHandle)` — условие; `get_char_in_car_passenger_seat(car, seat)` — точную сигнатуру проверяй через поиск.
- ID машин (из Data/default.ide): 270 Infernus, 172 Cheetah, 204 vicechee (Vice Cheetah), 171 Admiral, 175 Banshee, 226 Taxi, 183 Cabbie, 181 Bulldozer, 194 Firetruck, 190 Electrag, 200 Landstalker, 195 Glendale, 199 Idaho, 201 Manana, 173 Autogyro, 188 Huey, 189 Huey Hosp.
- Спавн машины:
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
- Одноразовое действие: пиши в `voice_action.lua`; после выполнения удаляй через `/api/scripts/delete`, чтобы не повторялось при следующем запуске.
- Постоянный скрипт (follow, HUD, автоматизация) — только по просьбе; имя `voice_<название>.lua`, внутри `while true do wait(...) ... end`; не вызывай игровое API из `imgui.on_draw` (для HUD опрашивай в main и рисуй кеш).

## Мост AI Bridge (`http://127.0.0.1:38765`)
- `GET /api/status` — игрок/позиция/SCM/скрипты.
- `GET /api/scripts` — список скриптов и файлов.
- `PUT /api/scripts/write?path=file.lua&reload=1` — тело запроса = Lua-код; reload=1 перезаписывает и перезагружает (если уже загружен).
- `POST /api/scripts/load?path=file.lua`, `/reload?path=file.lua` (без path — все), `/delete?path=file.lua`, `/unload|pause|resume?path=...`.
- `POST /api/console/exec` (body — команда консоли: `player`, `lua ...`, `script ...`).
- `POST /api/lua` — Lua в консольном состоянии (без игровых глобалов скриптов).
- `GET /api/log?lines=50`, `GET /api/screenshot` (PNG), `GET /api/scm/search?q=...`.
- `POST /api/voice` — текст в событие `onVoiceCommand`; `GET /api/mic/status`, `GET /api/mic/latest.wav`, `POST /api/audio/play` (WAV).
- `POST /api/console/print` — запись в игровую консоль.

## Вертолёты и стрелки на турелях (важно)
- Модели вертолётов (Data/default.ide): 173 autogyro, 188 huey, 189 hueyhosp, 213 maverick, 260 vcnmav, 261 polmav, 262 sparrow, 263 sesparow, 275 hunter, 279 chopper.
- Создание вертолёта: `request_model(188); ...; local heli = create_car(188, x+12.0, y+8.0, z+32.0)`. `set_car_heading(heli, 0.0)`, `set_heli_stabiliser(heli, true)`, `set_car_health(heli, 1000)`, `set_car_can_be_damaged(heli, false)` (если нужно). Движение: `heli_goto_coords(heli, x, y, z, speed)`; ориентация: `set_heli_orientation(heli, angle)`, `clear_heli_orientation(heli)`.
- Чтобы посадить стрелков на вертолёт и они не падали/не рубились лопастями, используйте именно `attach_char_to_car` (opcode 0x02B6): по описанию Sanny `Puts character into a turret on the vehicle, allowing them to shoot`.
  Точные параметры (проверяй через `/api/scm/search?q=attach_char_to_car`):
  `attach_char_to_car(char, vehicle, xOffset, yOffset, zOffset, heading, headingRange, weaponType)`.
  Сначала создайте персонажа через `create_char(pedType, modelId, x, y, z)` (например pedType 4? используйте корректный pedtype; можно взять модель 0/8/9? для бандита/полицейского смотрите default.ide), затем `attach_char_to_car(gunner, heli, offsetX, offsetY, offsetZ, heading, 180.0, weaponType)`.
  Два стрелка: один с offsetX=-0.6/offsetY=0.0/offsetZ=0.6, второй с offsetX=0.6/offsetY=0.0/offsetZ=0.6 (подберите небольшие смещения; heading 0 или 180, headingRange 180). После attach они висят на турели и стреляют, не выпадают.
  `weaponType` — ID оружия (нумерация строк Data/weapon.dat с нуля: 24 Skorpion, 25 Uzi, 27 Mp5, 28 M16, 29 AK47, 30 SniperRifle, 32 RocketLauncher, 35 Minigun; проверяйте актуальность по weapon.dat).
- `create_char_as_passenger(vehicle, pedType, modelId, seat)` и `warp_char_into_car_as_passenger(char, vehicle, seat)` сажают в пассажирское место (seat=-1 — любое свободное); для вертолёта обычные пассажирские места могут не работать как турель — для стрельбы используйте `attach_char_to_car`.
- `create_char_inside_car(vehicle, pedType, modelId)` — создаёт персонажа на водительское место.
- `create_random_char_as_driver(vehicle)`, `create_random_char_as_passenger(vehicle, seat)` — случайные NPC (для водителя/пассажира); им можно выдать оружие через `give_weapon_to_char(char, weaponType, ammo)` и `set_char_accuracy(char, accuracy)`.
- Полезно для боя: `set_char_health(char, 500)`, `set_char_can_be_shot_in_vehicle(char, true)` (иммунитет/защита в машине), `set_char_obj_kill_char_any_means(char, target)` / `set_char_obj_kill_char_on_foot(char, target)`, `set_char_forced_threat_to_char(char, target)`, `set_char_forced_threat_to_car(char, car)`, `set_char_obj_wait_in_car(char)`, `set_char_obj_enter_car_as_passenger(char, vehicle)`.
- `set_char_driveby_mode` / `set_player_driveby_mode` имеют недокументированные параметры (_p1, _p2) — не используй их без необходимости; обычный drive-by из машины работает и без них.
- Не используйте `create_random_char_as_*` и `warp_char_into_car_as_passenger` для вертолётных турелей — используйте `attach_char_to_car`.
- Управление вертолётом: не пытайтесь телепортировать его каждый кадр; используйте `heli_goto_coords` с обновлением раз в 0.8–2 сек, проверяйте `getCarPos(heli)`/`get_car_health(heli)`, при падении/уничтожении пересоздавайте и заново attach-ите стрелков.

## Полная документация сборки VCS20 MoonLoader (читать при сложных вопросах)
Все файлы доступны локально (у тебя есть read/shell):
- `../docs/ru/index.md` — полная русская документация сборки: установка, структура скрипта, метаданные, события, потоки, игровое API (`player`/`char`/`car`), все SCM-команды, ImGui API, встроенная консоль и редактор, команды консоли, `script`/`inicfg`/`memory`, AI Bridge, FAQ, архитектура.
- `../README.ru.md` — описание возможностей, архитектуры и ограничений сборки, список всех функций API.
- `../docs/scm/index.html` — поисковик по всем 1314 SCM-командам (opcode/name/args/types/output mask/condition).
- `../src/scm/ScmCommands.inc` — машинные дескрипторы всех 1314 SCM-команд (opcode, output mask, name, args, types, is_condition).
- `../src/scm/ScmMetadata.inc` — Sanny-метаданные: краткое описание и именованные входные/выходные параметры каждой команды.
- `../examples/*.lua` — готовые примеры: `hello.lua`, `game_api.lua`, `scm.lua`, `imgui.lua`, `ffi.lua`.
- `../src/lua/GameApi.cpp`, `src/lua/LuaBinder.cpp` — исходники реализаций Lua API (если нужно точное поведение).
- `../src/ai/AiBridge.cpp` — исходник HTTP-моста (эндпоинты и их точные ответы).

## Что умеет эта сборка (кратко)
- LuaJIT 2.1 (JIT + FFI + Lua 5.2 compat), каждый скрипт в отдельном `lua_State`, worker-поток; `main()`/события — корутины (`wait(ms)`, `wait(0)`, `wait(-1)`).
- Загрузка `scripts/*.lua` рекурсивно; метаданные `script_name/author/version/...`; события `onScriptLoad`, `onScriptTerminate`, `onSystemInitialized`, `onScriptMessage`, `onSystemMessage`, `onExitScript`, `onQuitGame`, `onVoiceCommand`; `addEventHandler(name, fn)`; `lua_thread.create`.
- Игровое API: `getPlayerPos/setPlayerPos`, `getPlayerCoordinates/setPlayerCoordinates`, `getPlayerPed/getPlayerPointer`, `getPlayerChar/getPlayerHandle`, `getPlayerHealth/setPlayerHealth`, `getPlayerArmour`, `getPlayerHeading/setPlayerHeading`, `getPlayerCar`, `isPlayerPlaying`, `isPlayerOnFoot`, `isPlayerInAnyCar`, `isPlayerDead/isPlayerAlive`, `getPlayerMoney/setPlayerMoney/addPlayerMoney`, `getCharPos/setCharPos`, `getCharHealth/setCharHealth`, `getCharArmour`, `getCharHeading/setCharHeading`, `getCharCar`, `isCharOnFoot/isCharInAnyCar/isCharDead/isCharStillAlive`, `getCarPos/setCarPos`, `getCarHealth/setCarHealth`, `getCarHeading/setCarHeading`, `getCarModel/getCarSpeed/deleteCar/markCarAsNoLongerNeeded`, `getGameTimer`, `getGroundZ`. Всё это доступно глобально и в таблицах `game`/`player`/`char`/`car`.
- SCM: все 1314 команд глобально и в `scm.*`, условия возвращают boolean; `start_new_script`, `call`, `call_not` вариативные. Позиции/хендлы/условия работают через SCM с fallback.
- ImGui 1.92: `imgui.on_draw(fn)`, окна/кнопки/слайдеры/ввод/таблицы/трейсы; НЕ вызывать игровое API/SCM и `wait()` внутри `on_draw` (иначе deadlock/тормоза). Рендер в D3D9 EndScene, при занятом Lua-локе повторяется последний кадр.
- Консоль F1: Console/Scripts/Editor/Live Edit; команды `help`, `commands`, `clear`, `echo`, `close`, `version`, `status`, `tab <console|scripts|editor|live>`, `fps`, `script ...`, `edit`, `cat`, `player`, `mem`, `scm`, `lua`, `log`; Lua API `console.exec/open/close/is_open/clear/print`.
- `script.load/find/list/get/this`, `inicfg.load/save` (`scripts/config/`), `memory.read/write` + typed get/set, `memory` через SafePatch не роняет игру, `getTickCount`, `isKeyDown`.
- AI Bridge (`http://127.0.0.1:38765`, порт меняется `MOONLOADER_AI_PORT`): status/scripts/read/write/reload/load/delete/unload/pause/resume/console exec/lua/scm search/log/screenshot/console print/mic/voice/audio.
- SAFE_PATCH: перехватывает нативные access violation/исключения в Lua-потоках, ImGui-колбэках, memory-хелперах и SCM-обработчиках (ставит скрипт на паузу), но НЕ спасает от внутренних CRT Debug Error/логических ошибок игры при неверных вызовах — поэтому важна точная сигнатура команд.

## Архитектура/сборка плагина (если спросят про исходники)
- `src/common.h` — все сигнатуры/оффсеты/vtable-слоты бинарника игры в одном месте.
- `src/game/GameMemory.*` — пед/координаты/SCM-хендл игрока; `src/game/D3D9FrameHook.*` — хук EndScene/Reset; `src/input/InputHook.*` — перехват ввода при открытой консоли; `src/core/SafePatch.*` — VEH+setjmp/longjmp защита; `src/ai/AiBridge.*`, `Microphone.*`, `Speaker.*` — HTTP-мост, микрофон (WinMM 16k mono), воспроизведение WAV; `src/scm/ScmBridge.*` — очередь SCM-вызовов, ротация слотов, SAFE_PATCH-обёртка обработчика; `src/lua/ScriptEngine.*`, `LuaScript.*`, `LuaThread.*`, `LuaBinder.*`, `GameApi.*`; `src/console/Console.*`, `ConsoleCommands.*`, `CodeEditor.*`; `src/ui/ImGuiLayer.*`, `ImGuiBinder.*`.
- Сборка: `make -j8` (x86_64-w64-mingw32-g++), установка `make install GAME_DIR=...` (атомарная замена DLL); `include/` — submodule загрузчика, `third_party/luajit`, `third_party/imgui`, `third_party/stb/stb_image_write.h`.
- Потоки: Lua-скрипты на worker-потоке; SCM-вызовы исполняются на игровом script-потоке (ожидание результата); ImGui/рендер — на render-потоке; AI Bridge — отдельный HTTP-поток; общий Lua-лок (`luaLock_`) сериализует Lua; `ScriptEngine::RenderImGui` при занятом локе повторяет последний кадр, F1 опрашивается до лока.

## Тон и качество голосового ассистента
- Говори по-русски живо и по-человечески, коротко (1–2 предложения), с лёгкой иронией и вкусом, без технического жаргона и чтения кода вслух. Не льсти и не извиняйся по несколько раз; лучше коротко исправь.
- Перед действием — точная сигнатура из /api/scm/search или этого файла; после действия — проверка /api/log?lines=20 (нет Lua error/SAFE_PATCH/timeout), при необходимости /api/status или /api/screenshot; временный voice_action.lua удалить после успеха.

## Модели, оружие и карта — подробные справочники (читать перед точными действиями)
- `.opencode/vcs_models.md` — все ID моделей из `Data/default.ide`: 111 транспортных средств (машины, мотоциклы, вертолёты, лодки) с типами/классами; 162 модели педов (ID, имя, pedtype); объектные модели оружия (330+). Используй для `create_car`, `request_model`, `create_char`, `create_random_char_as_*` и т.п.
- `.opencode/vcs_weapons.md` — все `weaponType` из `Data/weapon.dat` (нумерация с нуля: 0 Unarmed, 1 BrassKnuckle, ..., 12 Grenade, 17 Molotov, 18 Rocket, 19 Beretta, 20 Python, 21 Shotgun, 22 Spas12Shotgun, 23 StubbyShotgun, 24 Skorpion, 25 Uzi, 26 SilencedIngram, 27 Mp5, 28 M16, 29 AK47, 30 SniperRifle, 31 LaserScope, 32 RocketLauncher, 33 FlameThrower, 34 M249, 35 Minigun, 36 Detonator, 37 HeliCannon, 38 Camera, 39 Binoculars и т.д. — точный список в файле). Это ID для `give_weapon_to_char` и `attach_char_to_car(..., weaponType)`; НЕ путай с объектными моделями оружия из default.ide (330+).
- `.opencode/vcs_peds.md` — все модели педов (ID, имя, txd, pedtype, stat, anim group), статистика `pedstats.dat`, отношения/поведение `ped.dat`, группы `pedgrp.dat` по зонам и 171 SCM-команда для персонажей с точными сигнатурами и описаниями.
- `.opencode/vcs_map.md` — зоны `info.zon` с центром и границами; регионы карты (папки `Data/maps/*`) с приблизительными границами и высотами; выборка объектов-ориентиров (mansion, airport, hospital, police, mall, club, hotel, dock, bridge, island и т.д.). Точные координаты любого объекта можно найти в `<GAME_DIR>/Data/maps/<region>/*.ipl` (строки `inst`: id, name, interior, x, y, z, ...); для миссий/скриптов — в `Data/main.scm` и `Data/main.sc`.
- Для телепорта/меток: сначала выбери координаты в `vcs_map.md` или найди объект в IPL, проверь `getGroundZ(x,y,z)` перед `setPlayerPos`, чтобы не провалиться под карту.

## Хендлы и безопасность вызовов
- Не передавай -1 / 0 / 4294967295 как хендл в SCM-команды: это приводит к SAFE_PATCH. `store_car_char_is_in` вернёт -1, если персонаж не в машине; `getPlayerCar()` в нашем API в этом случае возвращает nil.
- Проверяй `does_vehicle_exist(h)` и `is_char_dead(h)` перед работой с сохранёнными хендлами; после перезапуска/уничтожения объекта хендл устаревает.
- `warp_char_into_car(char, vehicle)` — 2 аргумента (водительское место); `warp_char_into_car_as_passenger(char, vehicle, seat)` — 3 аргумента; `get_char_in_car_passenger_seat(vehicle, seat)` — только с валидным vehicle.
- Если в логе SAFE_PATCH/timeout — немедленно прекрати этот подход, не перебирай варианты аргументов; сообщи пользователю или используй проверенный аналог.
- Проверяй старые объекты: перед созданием нового вертолёта/машины удали старые (`delete_car`) или используй уже существующий, чтобы не плодить дубли и не оставлять камеру/игрока на старом транспорте.

## Частые искажения речи Whisper и быстрые ориентиры
- «савняк деса», «особняк деса», «сохранка Диаса» → особняк Диаса на Starfish Island; координаты StarGate (-372.6, -463.3, 11.3), центр острова ~(-430, -400, 10).
- «старший фейшайланд», «старфиш фейшайланд», «старфиш айленд» → Starfish Island (~-430, -400).
- «инфернос/инферно/фернос» → Infernus (модель 270). «вертолети» → вертолёт (188 huey / 213 maverick / 275 hunter и др.).
- Основные районы: Escobar Airport (-1636,-355), Viceport Docks (-894,-1564), Downtown/Business (-437,1133), Mall (417,1132), Ocean Beach (785,-1440), Washington Beach (901,-647), Vice Point (1014,481), Leaf Links Golf (-5,190), Fort Baxter (-1677,-179), Little Haiti (-984,86), Little Havana (-1015,-493), Gang areas (-354,-569), (-1145,65).
- Типовые сложные задачи делай одним скриптом: метка add_blip_for_coord(x,y,z) → возвращает blip (или add_blip_for_car(car) для машины); вертолёт create_car(188, x+12, y+8, z+32); посадить игрока пассажиром: warp_char_into_car_as_passenger(getPlayerChar(), heli, -1) (или create_char_inside_car для водителя, затем warp_char_into_car_as_passenger); водитель: create_char(pedType, modelId, x,y,z), затем warp_char_into_car(heli, driver)? точный порядок аргументов смотри /api/scm/search?q=warp_char_into_car; подъём: heli_goto_coords(heli, tx, ty, tz+30, 20) с обновлением раз в 1 сек; проверяй валидность хендлов и does_vehicle_exist.

## Частые ошибки в Lua-скриптах (не допускай)
- `getPlayerPos()` возвращает три значения: `local x, y, z = getPlayerPos()` (не таблицу! `ppos[1]` вызовет attempt to index a number value).
- `getCarPos(h)` возвращает три значения x,y,z; `getPlayerChar()`, `create_car()`, `create_char()`, `create_random_char_as_driver()`, `add_blip_for_coord()`, `add_blip_for_car()` возвращают хендл/блип.
- Одноразовый скрипт `voice_action.lua`: проверяй nil/0 хендлы; после `write?path=voice_action.lua&reload=1` скрипт сразу загружается и запускается; проверь `/api/log?lines=15`; при ошибке исправь и повтори только запись+reload.
- `warp_char_into_car_as_passenger(char, vehicle, seat)`: если не уверен в номере места — используй -1 (любое свободное пассажирское).

## Пейджер (pager) в VCS
- `add_pager_message(text_label, time_to_move_characters, priority, unk)` — показывает сообщение пейджера. Первый параметр — СУЩЕСТВУЮЩИЙ GXT-ключ (строка), а НЕ число! Рабочий пример: `add_pager_message('PAGE_01', 100, 1, 0)`. В декомпилированном main.scm: `add_pager_message 1@ 100 1 0`, где 1@ — текстовый label. Передача 0/чисел вместо GXT-ключа роняет игру (SAFE_PATCH) — так делать нельзя.
- `add_pager_message_with_number(text_label, number, time_to_move_characters, priority, unk)` — то же с числом: например `add_pager_message_with_number('EM_PAY', 500, 100, 1, 0)`.
- `is_pager_on()` — true, если пейджер сейчас отображается; `clear_pager()` — очистить пейджер.
- В `TEXT/american.gxt` есть ключи PAGE_01..PAGE_10, PAGE_21..PAGE_28, PAGE_41..PAGE_60 и др. Это готовые тексты игры; своего произвольного текста через пейджер без GXT-записи не покажешь. Для произвольного текста используй `print_big('KEY', time, style)` / `print_now(...)` с существующим GXT-ключом или `print_help` / HUD-функции MoonLoader.
- В игре v1.5.23+ `add_pager_message` принимает строку-ключ; в более старых DLL он объявлен как 4 int — сначала обнови игру до v1.5.23.

## Удаление всех машин и педов (без краша)
- НИКОГДА не перебирай хендлы 1..3000 с does_char_exist/does_vehicle_exist и delete_char/delete_car! Это удаляет сюжетных/миссионных/скриптовых педов и машины, на которых ещё держатся ссылки, и игра падает с page fault (use-after-free, адрес 0xdddddddddddddddd). Такой скрипт уже ронял игру.
- Безопасный способ — штатные SCM-команды очистки области: `clear_area(x, y, z, radius, clearParticles)` (022C) убирает машины и педов в радиусе; `clear_area_of_cars(x1,y1,z1,x2,y2,z2)` (0246) и `clear_area_of_chars(x1,y1,z1,x2,y2,z2)` (0295) убирают машины/педов в 3D-боксе. Они сами пропускают игрока и защищённые сюжетные сущности, не оставляя висячих ссылок.
- Для всей карты: несколько вызовов clear_area в центрах районов с радиусом 400–600 (или бокс от -1800,-2000,-100 до 1400,1500,250 для clear_area_of_cars/chars). z-координаты бери примерно 10–50. Пример: clear_area(0,0,20,600,0); clear_area(-1000,0,20,600,0); clear_area(1000,-1000,20,600,0); clear_area(1000,500,20,600,0); clear_area(-1000,-1000,20,600,0).
- После очистки подожди 500–1000 мс и проверь, что игрок жив/на связи через /api/status. Не создавай временный скрипт, который живёт дольше нужного: одноразовый скрипт должен отработать и завершиться.
- Не вызывай delete_char/delete_car для случайных хендлов и не трогай автомобиль игрока getPlayerCar()/getPlayerChar().

## Взрывы (add_explosion) — безопасный тип
- В VCS 20th Anniversary вызов `add_explosion(x, y, z, type)` с типами 0..2 (Grenade/Molotov/Rocket) роняет игру в обработчике взрывов (page fault в нативном коде, не ловится SAFE_PATCH). Используй только `type = 4` — проверенный безопасный вариант из декомпиляции игры. В плагине v1.5.24 типы вне 3..11 автоматически заменяются на 4, но в новых скриптах сразу пиши 4.

## Ввод в Lua (v1.6.0+)
- `isKeyDown(vk)` — зажата ли клавиша (VK-код, GetAsyncKeyState); `isKeyPressed(vk)` — нажатие в этом опросе (фронт).
- `isMouseButtonDown(btn)` / `isMouseButtonPressed(btn)`: btn = 0/"left", 1/"right", 2/"middle".
- `getMousePos()` -> x, y в координатах клиентской области окна игры; `setMousePos(x, y)` -> bool.
- `setCursorVisible(true/false)`, `isCursorVisible()` -> bool.
- Внутри `imgui.on_draw` дополнительно: `local io = imgui.get_io()` -> `io.mouse_pos {x,y}`, `io.mouse_down {left,right,middle}`, `io.mouse_clicked {left,right,middle}`, `io.mouse_released {left,right,middle}`, `io.mouse_wheel`, `io.display_size {w,h}`, `io.want_capture_mouse`, `io.want_capture_keyboard`.
- Отрисовка поверх экрана: `imgui.draw_line/rect/rect_filled/rect_filled_gradient/circle/circle_filled/ellipse/ellipse_filled/arc/triangle/triangle_filled/quad_filled/polyline/convex_poly_filled/ngon/ngon_filled/bezier_cubic/bezier_quadratic/text/text_centered`, `imgui.push_clip_rect/pop_clip_rect`, `imgui.measure_text`.
- Управление персонажем: `set_player_control(playerChar, 0/1)`.

## Расширенный memory API (v1.6.1+)
- `memory.base([module])` / `memory.module([module])` -> база (и размер) модуля; по умолчанию gta_vcs.exe.
- `memory.scan(pattern, [start], [end], [limit])` -> таблица адресов; `memory.find(pattern, [start], [end])` -> первый адрес; шаблон в hex-байтах с `??` (например `"48 8B 05 ?? ?? ?? ??"`).
- `memory.protect(addr, size, "rwx"|"rw"|"rx"|"r"|"x"|"noaccess")` -> ok, old; `memory.alloc(size)` -> адрес (RWX); `memory.free(addr)`.
- `memory.valid(addr, [size])`; `memory.readString(addr, [maxLen])`; `memory.writeString(addr, str, [nullTerminate])`; `memory.readBytes/writeBytes`; `getdouble/setdouble`; `getint64/setint64`; `getpointer/setpointer`.
- `memory.call(address, a1..a6)` — вызвать функцию с целочисленными/указательными аргументами (до 6, x64 integer ABI), вернуть rax числом; результат в double, указатели до 2^53 точны.
- `memory.hook(address, function(original, a, b, c, d, e, f) ... end)` -> id; до 6 integer/pointer аргументов; если вернуть число — оно станет возвратом функции; если вернуть nil — оригинал вызовется сам; `original(...)` вызывает оригинал; вернуть число после `original(...)` можно для модификации. `memory.unhook(id)`, `memory.unhookAll()`, `memory.callOriginal(id, ...)`, `memory.hookEnabled(id, bool)`, `memory.hookStats(id)` -> {calls, skipped, errors, enabled, active, target}. Хуки через MinHook (до 64), авто-снятие при выгрузке скрипта. В коллбэке нельзя вызывать SCM-команды (он может выполняться в игровом потоке); memory/FFI/print можно. Если Lua-поток занят, коллбэк пропускается (skipped++) и вызывается оригинал.
- VCS-хелперы: `char.getPointer(handle)` -> адрес CPed (native pointer) или nil; `player.getPointer()`/`getPlayerPed()` -> адрес игрока; `game.offsets` = {positionX=0x38, positionY=0x3C, positionZ=0x40, pedInVehicleFlag=0x4E0, pedVehiclePointer=0x4D8, poolEntityStride=0x970}.

- API камеры: `camera.set_free(x,y,z,yawDeg,pitchDeg)` / `camera.set_pose`, `camera.disable_free()` / `camera.restore()`, `camera.is_free()`; `setGameInputBlocked(bool)`, `isWindowFocused()`; `player.setFrozen/fastReload/InfiniteSprint/ControlEnabled/addArmour`; `hud.setVisible/setRadarVisible`; `blip.addForCar/remove/clearAll`; `char.exists/delete/setAccuracy/killOnFoot/setForcedThreat/addArmour`; `car.exists/delete`; `game.requestModel/clearArea/setTimeOfDay/forceWeatherNow/addExplosion`; `scm.safe.<command>(...)` -> `true, results...` или `false, err`.

## API improvements (post-1.6.19, local)
- `InputState` singleton (`src/input/InputState.*`): input sampled once per Lua tick; new `isKeyReleased/isKeyUp`, `isMouseButtonReleased`, `input` table (`keyState`, `mouseButtonState`, etc.), focus loss resets edges.
- SCM introspection: `scm.count`, `scm.find(query, limit)`, `scm.describe(name|opcode)`, `scm.invoke(name, ...)`, `scm.invokeSafe(name, ...)`; O(1) command lookup via CommandIndex; descriptor includes metadata, inputs/outputs arrays, variadic flag.
- Game state API: `game.getState()`, `game.state` constants, `game.isGameLoaded()/isLoaded()`, `game.isMenuActive()`, `game.skipIntro()`; `isPlayerPlaying()` now requires GS_PLAYING_GAME + player ped.
- Typed APIs expanded: player wanted/weapons/max health/armour; char max health/weapons/frozen; blip addForCoord/addForChar/addForObject/addSpriteForCoord/setColor/setScale/setDimmed/setDisplay; game.getTimeOfDay/isModelLoaded/markModelAsNoLongerNeeded/playSoundAt.
- Fixed `set_player_fast_reload`/`set_player_never_gets_tired`/`set_player_control` crashing: VCS expects player **ped handle**, not index 0.
- Fixed `addEventHandler`/`removeEventHandler`/`imgui.on_draw` ref capture (must use caller coroutine state, not main state); `removeEventHandler` implemented and returns count; LuaThread now unrefs its coroutine on destruction.
- `package.path` includes `<game>/scripts/?.lua` and `?/init.lua`.
- VCS offsets in `common::GameOffsets`: GameState RVA 0x25499C4, FrontEndManager RVA 0x19B5EF0 (+0x44 menuActive, +0x45 wantToRestart, +0x48 wantToLoad, +0x78 gameNotLoaded), NoMovies RVA 0x1B513D3, MovieSkipFlag RVA 0x2549FE0.
- Auto-load script: `examples/autoload.lua` v1.2 (uses game.skipIntro; calls checkSlot 0x880A40, doSettings 0x6032A0, sets wantToRestart/wantToLoad on rsFRONTENDIDLE hook 0x69A7C0).
- Smoke test script: `tests/api_smoke.lua` (can be copied into game scripts temporarily; waits for `isPlayerPlaying()`/`game.isGameLoaded()`/`getPlayerChar()`).

- `GameActions` (`src/game/GameActions.*`): async `game.loadSave(slot)` queue processed on game logic thread through internal MinHook on rsFRONTENDIDLE RVA 0x69A7C0; calls CheckSlot RVA 0x880A40 + DoSettings RVA 0x6032A0 then writes wantToRestart/wantToLoad. Status via `game.getLoadStatus()`, cancel via `game.cancelLoadSave()`. Do NOT call DoSettingsBeforeStartingAGame from D3D9 EndScene/render hook (stack overflow) - must be game logic thread.
- `examples/autoload.lua` v1.3 now just calls `game.skipIntro()` + `game.loadSave(0)` and waits for `game.isGameLoaded()`.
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
