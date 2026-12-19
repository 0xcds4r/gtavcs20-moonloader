-- Vice City Sandbox: a larger example script for VCS20 MoonLoader.
-- Open/close the menu with F2. All game actions are queued from ImGui and
-- executed safely from the main coroutine.
script_name("Vice City Sandbox")
script_author("0xcds4r")
script_version("1.0")
script_description("Player, vehicle, weather and zombie sandbox with an ImGui menu")

local VK_F2 = 0x71
local ZOMBIE_MODEL = 154
local ZOMBIE_PTYPE = 5 -- CIVMALE

local LANDMARKS = {
    { name = "Diaz Mansion (Starfish)", x = -430.0, y = -400.0, z = 11.0 },
    { name = "Downtown", x = -437.0, y = 1133.0, z = 12.0 },
    { name = "Mall", x = 417.0, y = 1132.0, z = 12.0 },
    { name = "Ocean Beach", x = 785.0, y = -1440.0, z = 16.0 },
    { name = "Airport", x = -1636.0, y = -355.0, z = 14.0 },
    { name = "Viceport Docks", x = -894.0, y = -1564.0, z = 12.0 },
    { name = "Little Haiti", x = -984.0, y = 86.0, z = 12.0 },
    { name = "Little Havana", x = -1015.0, y = -493.0, z = 12.0 },
    { name = "Vice Point", x = 1014.0, y = 481.0, z = 16.0 },
    { name = "Golf Course", x = -5.0, y = 190.0, z = 12.0 },
    { name = "Fort Baxter", x = -1677.0, y = -179.0, z = 16.0 },
}

local VEHICLES = {
    { name = "Infernus", model = 270 },
    { name = "Cheetah", model = 172 },
    { name = "Banshee", model = 175 },
    { name = "Admiral", model = 171 },
    { name = "Taxi", model = 226 },
    { name = "Cabbie", model = 183 },
    { name = "Landstalker", model = 200 },
    { name = "Firetruck", model = 194 },
    { name = "Bulldozer", model = 181 },
    { name = "Maverick", model = 213 },
    { name = "Huey", model = 188 },
}

local WEATHERS = {
    { name = "Extra Sunny", id = 0 },
    { name = "Sunny", id = 1 },
    { name = "Cloudy", id = 2 },
    { name = "Rainy", id = 3 },
    { name = "Foggy", id = 4 },
}

local function namesOf(list, fmt)
    local names = {}
    for i, item in ipairs(list) do
        names[i] = fmt and fmt(item) or item.name
    end
    return names
end

local LANDMARK_NAMES = namesOf(LANDMARKS)
local VEHICLE_NAMES = namesOf(VEHICLES, function(v) return v.name .. " (" .. v.model .. ")" end)
local WEATHER_NAMES = namesOf(WEATHERS)

local state = {
    open = false,
    tab = 1,
    status = "Ready",
    statusUntil = 0,
    landmark = 1,
    vehicle = 1,
    weather = 1,
    hour = 12,
    hint = true,
    playerInfo = {},
    spawnedVehicles = {},
    spawnedPeds = {},
}

local actions = {}

local function setStatus(text)
    state.status = tostring(text)
    state.statusUntil = getTickCount() + 4500
end

local function enqueue(label, fn)
    actions[#actions + 1] = { label = label, fn = fn }
end

local function waitForPlayer()
    while not isPlayerPlaying() do
        wait(200)
    end
end

local function requestModel(model)
    pcall(request_model, model)
    for _ = 1, 60 do
        wait(50)
        if has_model_loaded(model) then return true end
    end
    return false
end

local function spawnVehicle(label, model)
    waitForPlayer()
    if not requestModel(model) then return label .. ": model did not load" end
    local x, y, z = getPlayerPos()
    if not x then return label .. ": player position unavailable" end
    local car = create_car(model, x + 4.0, y + 4.0, z)
    if not car or car == 0 or car == -1 or car == 4294967295 then
        return label .. ": create_car failed"
    end
    pcall(set_car_heading, car, 0.0)
    local okBlip, blip = pcall(add_blip_for_car, car)
    local entry = { handle = car, blip = (okBlip and type(blip) == "number") and blip or nil }
    state.spawnedVehicles[#state.spawnedVehicles + 1] = entry
    return label .. ": spawned"
end

local function clearSpawnedVehicles()
    local count = 0
    for i = #state.spawnedVehicles, 1, -1 do
        local entry = table.remove(state.spawnedVehicles, i)
        if entry.blip then pcall(remove_blip, entry.blip) end
        local ok, exists = pcall(does_vehicle_exist, entry.handle)
        if ok and exists then
            pcall(delete_car, entry.handle)
            count = count + 1
        end
    end
    return "Removed vehicles: " .. count
end

local function spawnZombie()
    waitForPlayer()
    if #state.spawnedPeds >= 8 then return "Too many zombies; clear first" end
    if not requestModel(ZOMBIE_MODEL) then return "Zombie model did not load" end
    local x, y, z = getPlayerPos()
    local pchar = getPlayerChar()
    if not x or not pchar then return "Player unavailable" end
    local ped = create_char(ZOMBIE_PTYPE, ZOMBIE_MODEL, x + 3.0, y + 3.0, z)
    if not ped or ped == 0 or ped == -1 or ped == 4294967295 then
        return "create_char failed"
    end
    pcall(set_char_health, ped, 90)
    pcall(set_char_accuracy, ped, 35)
    pcall(set_char_obj_kill_char_on_foot, ped, pchar)
    pcall(set_char_forced_threat_to_char, ped, pchar)
    state.spawnedPeds[#state.spawnedPeds + 1] = ped
    return "Zombie spawned (" .. #state.spawnedPeds .. "/8)"
end

local function clearZombies()
    local count = 0
    for i = #state.spawnedPeds, 1, -1 do
        local ped = table.remove(state.spawnedPeds, i)
        local ok, exists = pcall(does_char_exist, ped)
        if ok and exists then
            pcall(delete_char, ped)
            count = count + 1
        end
    end
    return "Removed zombies: " .. count
end

local function healPlayer()
    waitForPlayer()
    setPlayerHealth(100)
    pcall(setPlayerHealth, 100)
    local pchar = getPlayerChar()
    if pchar then pcall(add_armour_to_char, pchar, 100) end
    return "Health and armour restored"
end

local function giveMoney()
    waitForPlayer()
    addPlayerMoney(1000)
    return "Added $1000"
end

local function teleportTo(lm)
    waitForPlayer()
    if not setPlayerPos(lm.x, lm.y, lm.z) then return "Teleport failed" end
    wait(400)
    return "Teleported: " .. lm.name
end

local function clearTraffic()
    waitForPlayer()
    local x, y, z = getPlayerPos()
    if not x then return "Player position unavailable" end
    pcall(clear_area, x, y, z, 80.0, 0)
    return "Cleared traffic in 80 m radius"
end

local function setTime()
    waitForPlayer()
    pcall(set_time_of_day, state.hour, 0)
    return string.format("Time set to %02d:00", state.hour)
end

local function setWeather()
    waitForPlayer()
    local weather = WEATHERS[state.weather] or WEATHERS[1]
    pcall(force_weather_now, weather.id)
    return "Weather: " .. weather.name
end

local function blowSomethingUp()
    waitForPlayer()
    local x, y, z = getPlayerPos()
    if not x then return "Player position unavailable" end
    -- Safe explosion type 4 (see vcs_knowledge.md); 25 m away from the player.
    pcall(add_explosion, x + 25.0, y + 25.0, z, 4)
    return "Boom! Explosion spawned 25 m away"
end

local function clearBlips()
    for _, entry in ipairs(state.spawnedVehicles) do
        if entry.blip then
            pcall(remove_blip, entry.blip)
            entry.blip = nil
        end
    end
    pcall(clear_all_radar_blips)
    return "Radar blips cleared"
end

local function refreshPlayerInfo()
    local info = {}
    if isPlayerPlaying() then
        local x, y, z = getPlayerPos()
        info.x, info.y, info.z = x, y, z
        info.health = getPlayerHealth()
        info.armour = getPlayerArmour()
        info.money = getPlayerMoney()
        local car = getPlayerCar()
        if car and car ~= 0 then info.car = car end
    end
    state.playerInfo = info
end

local function processActions()
    while #actions > 0 do
        local item = table.remove(actions, 1)
        local ok, result = pcall(item.fn)
        setStatus(item.label .. " — " .. (ok and tostring(result) or ("error: " .. tostring(result))))
        wait(50)
    end
end

imgui.on_draw(function()
    if state.hint and not state.open then
        local flags = bit.bor(imgui.window_flags.no_title_bar, imgui.window_flags.always_auto_resize,
            imgui.window_flags.no_background, imgui.window_flags.no_move,
            imgui.window_flags.no_saved_settings, imgui.window_flags.no_focus_on_appearing,
            imgui.window_flags.no_nav_inputs)
        imgui.set_next_window_pos(1520, 24)
        if imgui.begin_window("##sandbox_hint", flags) then
            imgui.text_colored("Vice Sandbox: F2", 0.95, 0.72, 0.35, 0.9)
            imgui.end_window()
        end
    end
    if not state.open then return end

    imgui.set_next_window_pos(80, 80, 0)
    imgui.set_next_window_size(560, 560, 0)
    if imgui.begin_window("Vice City Sandbox##main", nil) then
        local tabs = { "Player", "Vehicles", "Zombies", "World", "Help" }
        for i, name in ipairs(tabs) do
            if i > 1 then imgui.same_line() end
            if imgui.button(name) then state.tab = i end
        end
        imgui.separator()

        if state.tab == 1 then
            local info = state.playerInfo
            if info.x then
                imgui.text(string.format("Position: %.1f, %.1f, %.1f", info.x, info.y, info.z))
                imgui.text(string.format("Health: %s   Armour: %s   Money: %s",
                    tostring(info.health), tostring(info.armour), tostring(info.money)))
                if info.car then
                    imgui.text("Vehicle handle: " .. tostring(info.car))
                else
                    imgui.text("On foot")
                end
            else
                imgui.text("Load a save to use player actions")
            end
            imgui.separator()
            if imgui.button("Heal + Armour") then
                enqueue("Heal", healPlayer)
            end
            imgui.same_line()
            if imgui.button("+$1000") then
                enqueue("Money", giveMoney)
            end
            imgui.same_line()
            if imgui.button("Clear traffic (80m)") then
                enqueue("Clear traffic", clearTraffic)
            end
            imgui.separator()
            imgui.text("Teleport:")
            state.landmark = imgui.combo("Landmark", state.landmark, LANDMARK_NAMES)
            if imgui.button("Teleport to landmark") then
                local lm = LANDMARKS[state.landmark]
                if lm then enqueue("Teleport", function() return teleportTo(lm) end) end
            end
        elseif state.tab == 2 then
            state.vehicle = imgui.combo("Vehicle model", state.vehicle, VEHICLE_NAMES)
            if imgui.button("Spawn vehicle in front") then
                local v = VEHICLES[state.vehicle]
                if v then
                    enqueue("Spawn " .. v.name, function() return spawnVehicle(v.name, v.model) end)
                end
            end
            imgui.same_line()
            if imgui.button("Clear spawned vehicles") then
                enqueue("Clear vehicles", clearSpawnedVehicles)
            end
            imgui.separator()
            imgui.text("Spawned vehicles: " .. #state.spawnedVehicles)
            imgui.text("Tip: vehicles get a radar blip and are removed with the clear button.")
        elseif state.tab == 3 then
            imgui.text(string.format("Tracked zombies: %d / 8", #state.spawnedPeds))
            if imgui.button("Spawn zombie attacker") then
                enqueue("Zombie", spawnZombie)
            end
            imgui.same_line()
            if imgui.button("Clear zombies") then
                enqueue("Clear zombies", clearZombies)
            end
            imgui.separator()
            imgui.text("Zombies are created and tracked by this script only, so cleanup is safe.")
        elseif state.tab == 4 then
            local hour, changed = imgui.slider_int("Hour", state.hour, 0, 23)
            if changed then state.hour = hour end
            if imgui.button("Apply time") then enqueue("Time", setTime) end
            imgui.separator()
            state.weather = imgui.combo("Weather", state.weather, WEATHER_NAMES)
            if imgui.button("Apply weather") then enqueue("Weather", setWeather) end
            imgui.separator()
            if imgui.button("Safe explosion (25m away)") then
                enqueue("Explosion", blowSomethingUp)
            end
            imgui.same_line()
            if imgui.button("Clear radar blips") then
                enqueue("Blips", clearBlips)
            end
        elseif state.tab == 5 then
            imgui.text_wrapped("F2 — open/close this menu. All buttons only queue actions; " ..
                "game API and SCM commands run in main() with wait().")
            imgui.separator()
            imgui.bullet_text("Player: heal, armour, money, safe traffic cleanup, teleports")
            imgui.bullet_text("Vehicles: spawn any listed model and remove spawned vehicles")
            imgui.bullet_text("Zombies: spawn up to 8 attackers and clear only script-owned peds")
            imgui.bullet_text("World: time, weather, safe explosion type 4, radar blips")
            imgui.separator()
            imgui.text("Status: " .. (getTickCount() <= state.statusUntil and state.status or "Ready"))
        end

        imgui.separator()
        local io = imgui.get_io()
        imgui.text(string.format("FPS: %.0f  Mouse: %.0f, %.0f",
            io.delta_time > 0 and (1.0 / io.delta_time) or 0,
            io.mouse_pos[1], io.mouse_pos[2]))
        imgui.end_window()
    end
end)

function main()
    print("Vice City Sandbox loaded: press F2")
    local nextInfo = 0
    while true do
        wait(100)
        if isKeyPressed(VK_F2) then
            state.open = not state.open
            imgui.set_input_capture(state.open)
            nextInfo = 0
        end
        local now = getTickCount()
        if state.open and now >= nextInfo then
            nextInfo = now + 500
            refreshPlayerInfo()
        end
        processActions()
    end
end
