script_name("API Test")
script_author("0xcds4r")
script_version("1.0")
script_version_number(7)
script_url("https://example.test/script")
script_moonloader(20)
script_dependencies({ "dep1.lua", "dep2.lua" })
script_properties("prop1", { "prop2", "prop3" })

local lifecycle = { load = 0, start = 0, save = 0, saveSlot = nil }
local windowMessages = { count = 0, last = nil, globalCount = 0 }

function onWindowMessage(msg, wparam, lparam)
    windowMessages.globalCount = windowMessages.globalCount + 1
end

addEventHandler("onWindowMessage", function(msg, wparam, lparam)
    windowMessages.count = windowMessages.count + 1
    windowMessages.last = msg
end)

function onLoadGame()
    lifecycle.load = lifecycle.load + 1
    print("API_TEST_EVENT onLoadGame")
end

function onStartNewGame()
    lifecycle.start = lifecycle.start + 1
    print("API_TEST_EVENT onStartNewGame")
end

function onSaveGame(slot)
    lifecycle.save = lifecycle.save + 1
    lifecycle.saveSlot = slot
    print("API_TEST_EVENT onSaveGame " .. tostring(slot))
end

local function testReloadAndDeps(scriptsPath, check)
    local depFile = scriptsPath .. "zz_dep.lua"
    local victim3File = scriptsPath .. "zz_victim3.lua"
    local depLoadMarker = scriptsPath .. "zz_dep_load.tmp"
    local victim3LoadMarker = scriptsPath .. "zz_victim3_load.tmp"
    local victim3ReloadMarker = scriptsPath .. "zz_victim3_reload.tmp"
    os.remove(depLoadMarker)
    os.remove(victim3LoadMarker)
    os.remove(victim3ReloadMarker)
    local dfh = io.open(depFile, "wb")
    if dfh then
        dfh:write("local function mark(name)\n" ..
            "  local f = io.open(getScriptsDirectory() .. \"\\\\\" .. name, \"wb\")\n" ..
            "  if f then f:write(\"1\"); f:close() end\n" ..
            "end\n" ..
            "function onScriptLoad(s) mark(\"zz_dep_load.tmp\") end\n" ..
            "function main()\n  while true do wait(1000) end\nend\n")
        dfh:close()
    end
    local v3f = io.open(victim3File, "wb")
    if v3f then
        v3f:write("script_dependencies(\"zz_dep.lua\")\n" ..
            "local function mark(name)\n" ..
            "  local f = io.open(getScriptsDirectory() .. \"\\\\\" .. name, \"wb\")\n" ..
            "  if f then f:write(\"1\"); f:close() end\n" ..
            "end\n" ..
            "function onScriptLoad(s) mark(\"zz_victim3_load.tmp\") end\n" ..
            "function onScriptReload(s) mark(\"zz_victim3_reload.tmp\") end\n" ..
            "function main()\n  while true do wait(100) end\nend\n")
        v3f:close()
    end
    local parentId = thisScript().id
    local victim3 = script.load("zz_victim3.lua")
    local duplicate = victim3 and script.load("zz_victim3.lua") or nil
    if victim3 then wait(150) end
    local depLoaded = script.find("zz_dep") ~= nil
    local victim3Loaded = doesFileExist(victim3LoadMarker)
    local duplicateOk = duplicate ~= nil and victim3 ~= nil and duplicate.id == victim3.id
    os.remove(victim3ReloadMarker)
    local reloadReturned = false
    if victim3 then
        victim3:reload()
        reloadReturned = true
        wait(400)
    end
    local reloaded = script.find("zz_victim3")
    local singleReloadOk = reloadReturned and reloaded ~= nil and victim3 ~= nil and
        reloaded.id ~= victim3.id and victim3:isValid() == false and
        thisScript().id == parentId and doesFileExist(victim3ReloadMarker)
    check("script dependencies", depLoaded and depLoadMarker ~= nil and doesFileExist(depLoadMarker),
        tostring(depLoaded))
    check("script.load dedupe", duplicateOk, tostring(victim3 and victim3.id) .. "/" .. tostring(duplicate and duplicate.id))
    check("script single reload + onScriptReload", singleReloadOk,
        tostring(reloaded and reloaded.id) .. "/" .. tostring(victim3 and victim3.id) .. "/" .. tostring(thisScript().id))
    if reloaded then reloaded:unload() end
    local depScript = script.find("zz_dep")
    if depScript then depScript:unload() end
    wait(250)
    os.remove(depFile)
    os.remove(victim3File)
    os.remove(depLoadMarker)
    os.remove(victim3LoadMarker)
    os.remove(victim3ReloadMarker)

end

local function testSharedState(check)
    shared.set("api_num", 42)
    shared.set("api_str", "ok")
    shared.set("api_bool", true)
    check("shared state", shared.get("api_num") == 42 and shared.get("api_str") == "ok" and
        shared.get("api_bool") == true and shared.get("api_missing", "default") == "default")
    local found = false
    for _, key in ipairs(shared.keys()) do
        if key == "api_num" then found = true end
    end
    shared.remove("api_num")
    shared.remove("api_str")
    shared.remove("api_bool")
    check("shared keys/remove", found and shared.get("api_num") == nil and
        require("shared") == shared)
end

local function testGameplayEvents(check)
    local seen = { ped = nil, vehicle = nil, mission = 0 }
    local function onPed(handle) seen.ped = handle end
    local function onVehicle(handle) seen.vehicle = handle end
    local function onMission() seen.mission = seen.mission + 1 end
    addEventHandler("onPedKilled", onPed)
    addEventHandler("onVehicleDestroyed", onVehicle)
    addEventHandler("onMissionPassed", onMission)

    local px, py, pz = getPlayerPos()
    local ped = px and char.create(14, px + 3.0, py + 3.0, pz, 4, 0.0) or nil
    if ped then
        char.setHealth(ped, 0)
        local started = getTickCount()
        while not seen.ped and getTickCount() - started < 1500 do wait(50) end
        check("onPedKilled event", seen.ped == ped, tostring(seen.ped) .. "/" .. tostring(ped))
        if char.exists(ped) then char.delete(ped) end
    end
    local carHandle = px and car.create(270, px + 4.0, py + 4.0, pz, 0.0) or nil
    if carHandle then
        car.setHealth(carHandle, 0)
        local started = getTickCount()
        while not seen.vehicle and getTickCount() - started < 1500 do wait(50) end
        check("onVehicleDestroyed event", seen.vehicle == carHandle,
            tostring(seen.vehicle) .. "/" .. tostring(carHandle))
        if car.exists(carHandle) then car.delete(carHandle) end
    end
    local missionOk = scm.invokeSafe("register_mission_passed", "api_test")
    local started = getTickCount()
    while seen.mission == 0 and getTickCount() - started < 1500 do wait(50) end
    check("onMissionPassed event", missionOk == true and seen.mission >= 1, tostring(seen.mission))

    check("global entity events API", type(game.setGlobalEntityEvents) == "function" and
        game.getGlobalEntityEvents() == true)
    local untrackedCar = px and car.create(270, px + 6.0, py + 6.0, pz, 0.0) or nil
    if untrackedCar then
        game.untrackVehicle(untrackedCar)
        seen.vehicle = nil
        car.setHealth(untrackedCar, 0)
        local waitStart = getTickCount()
        while seen.vehicle ~= untrackedCar and getTickCount() - waitStart < 1500 do wait(50) end
        check("onVehicleDestroyed untracked via global pool", seen.vehicle == untrackedCar)
        if car.exists(untrackedCar) then car.delete(untrackedCar) end
    end

    removeEventHandler("onPedKilled", onPed)
    removeEventHandler("onVehicleDestroyed", onVehicle)
    removeEventHandler("onMissionPassed", onMission)
end


local function testEntityObjects(check)
    local px, py, pz = getPlayerPos()
    local handle = getPlayerChar()
    local peds = game.getPeds()
    local found = false
    for _, h in ipairs(peds) do if h == handle then found = true; break end end
    check("game.getPeds pool", type(peds) == "table" and #peds > 0 and found, #peds)
    local nearby = px and game.getNearbyPeds(px, py, pz, 100.0, 16) or {}
    local nearFound = false
    for _, h in ipairs(nearby) do if h == handle then nearFound = true; break end end
    check("game.getNearbyPeds", nearFound, #nearby)
    local ped = player.getPed()
    local posOk = false
    if ped then
        local x, y = ped:getPos()
        local ex, ey = getPlayerPos()
        posOk = x ~= nil and math.abs(x - ex) < 1.0 and math.abs(y - ey) < 1.0
    end
    check("Ped OOP", ped ~= nil and ped:getHandle() == handle and ped:exists() == true and
        ped:isValid() == true and ped:getHealth() == getPlayerHealth() and posOk and
        tostring(ped):find("Ped", 1, true) ~= nil,
        tostring(ped and ped:getHandle()) .. "/" .. tostring(handle))
    local wrapped = char.wrap(handle)
    check("char.wrap", wrapped ~= nil and wrapped:getHandle() == handle and
        char.wrap(nil) == nil and char.wrap(0) == nil)
    local carHandle = px and car.create(270, px + 4.0, py + 4.0, pz, 0.0) or nil
    if carHandle then
        local veh = car.wrap(carHandle)
        check("Vehicle OOP", veh ~= nil and veh:getHandle() == carHandle and
            veh:exists() == true and veh:getModel() == 270 and veh:getMaxHealth() > 0 and
            veh:isModel(270) == true and type(veh:isOnScreen()) == "boolean" and
            tostring(veh):find("Vehicle", 1, true) ~= nil)
        local tracked = game.getTrackedVehicles()
        local inTracked = false
        for _, h in ipairs(tracked) do if h == carHandle then inTracked = true; break end end
        check("tracked vehicles", inTracked, #tracked)
        local allVehicles = game.getVehicles()
        local inAll = false
        for _, h in ipairs(allVehicles) do if h == carHandle then inAll = true; break end end
        check("game.getVehicles pool", inAll and #allVehicles > 0, #allVehicles)
        local nearVehicles = game.getNearbyVehicles(px, py, pz, 50.0, 16)
        local inNear = false
        for _, h in ipairs(nearVehicles) do if h == carHandle then inNear = true; break end end
        check("game.getNearbyVehicles", inNear, #nearVehicles)
        veh:delete()
    end
    local objHandle = px and object.create(1165, px + 5.0, py + 5.0, pz) or nil
    if objHandle then
        local obj = object.wrap(objHandle)
        check("Object OOP", obj ~= nil and obj:getHandle() == objHandle and obj:exists() == true and
            obj:isValid() == true and type(obj:getPos()) == "number" and
            tostring(obj):find("Object", 1, true) ~= nil)
        local allObjects = game.getObjects()
        local inObjects = false
        for _, h in ipairs(allObjects) do if h == objHandle then inObjects = true; break end end
        check("game.getObjects pool", inObjects and #allObjects > 0, #allObjects)
        local nearObjects = game.getNearbyObjects(px, py, pz, 50.0, 32)
        local inNearObjects = false
        for _, h in ipairs(nearObjects) do if h == objHandle then inNearObjects = true; break end end
        check("game.getNearbyObjects", inNearObjects, #nearObjects)
        obj:delete()
    else
        check("Object OOP", false, "object.create failed")
    end
    local fake = object.wrap(0xFFFF)
    check("Object wrap invalid", fake ~= nil and fake:getHandle() == 0xFFFF and
        fake:exists() == false and object.wrap(0) == nil)
end

function main()
    local errors = 0
    local function check(name, cond, detail)
        print("API_TEST " .. (cond and "PASS" or "FAIL") .. " " .. name ..
            (detail ~= nil and (" :: " .. tostring(detail)) or ""))
        if not cond then errors = errors + 1 end
    end

    local waited = 0
    while not (isPlayerPlaying() and game.isGameLoaded() and getPlayerChar()) and waited < 30000 do
        wait(100)
        waited = waited + 100
    end
    wait(300)

    check("lifecycle load event", lifecycle.load >= 1 and lifecycle.start == 0,
        tostring(lifecycle.load) .. "/" .. tostring(lifecycle.start))
    check("lifecycle handlers", type(onSaveGame) == "function" and type(onStartNewGame) == "function")
    if windowMessages.count == 0 then wait(500) end
    check("onWindowMessage event", windowMessages.count > 0 and windowMessages.globalCount > 0 and
        type(windowMessages.last) == "number",
        tostring(windowMessages.count) .. "/" .. tostring(windowMessages.globalCount) .. "/" ..
        tostring(windowMessages.last))
    check("game state", game.getState() == game.state.PLAYING_GAME and game.isGameLoaded() and
        not game.isMenuActive(), tostring(game.getState()))
    check("game load status", type(game.getLoadStatus) == "function" and
        game.getLoadStatus() == "idle" and type(game.cancelLoadSave) == "function",
        tostring(game.getLoadStatus()))
    check("game loadSave validation", game.loadSave(-1) == false and game.loadSave(8) == false and game.loadSave(32) == false)
    check("game saveGame validation", game.saveGame(-1) == false and game.saveGame(8) == false)
    local saveDir = getSaveDirectory()
    local info0 = game.getSaveSlotInfo(0)
    local info7 = game.getSaveSlotInfo(7)
    check("save slot info", type(saveDir) == "string" and doesDirectoryExist(saveDir) == true and
        type(info0) == "table" and info0.exists == true and info0.valid == true and
        type(info0.size) == "number" and info0.size > 0 and type(info0.modified) == "number" and
        info0.modified > 0 and type(info7) == "table" and info7.exists == false and
        info7.valid == false and game.isSaveSlotValid(0) == true and
        game.isSaveSlotValid(7) == false and game.getSaveSlotInfo(-1) == nil and
        game.getSaveSlotInfo(8) == nil and game.getSaveSlotInfo(0).slot == 0,
        tostring(saveDir) .. "/" .. tostring(info0 and info0.size))
    local metaSelf = script.this
    check("script metadata properties", metaSelf ~= nil and metaSelf.versionNumber == 7 and
        metaSelf.url == "https://example.test/script" and metaSelf.moonloaderVersion == 20 and
        type(metaSelf.dependencies) == "table" and #metaSelf.dependencies == 2 and
        metaSelf.dependencies[1] == "dep1.lua" and metaSelf.dependencies[2] == "dep2.lua" and
        type(metaSelf.properties) == "table" and #metaSelf.properties == 3 and
        metaSelf.properties[3] == "prop3")
    check("script invalid lookups", script.load("__no_such_script__.lua") == nil and
        script.find("__no_such_script__") == nil and script.get(999999) == nil and
        script.this ~= nil and script.this.id == thisScript().id)
    check("input table", type(input) == "table" and type(input.keyState) == "function" and
        type(input.mouseButtonState) == "function")
    check("isKeyReleased global", type(isKeyReleased) == "function" and type(isKeyUp) == "function")
    check("input compat aliases", type(isKeyJustPressed) == "function" and
        type(wasKeyPressed) == "function" and type(isKeyJustReleased) == "function" and
        type(wasKeyReleased) == "function" and type(input.isKeyJustPressed) == "function" and
        type(input.wasKeyPressed) == "function" and isKeyJustPressed(0x41) == isKeyPressed(0x41) and
        input.isKeyJustReleased(0x41) == isKeyReleased(0x41))
    check("cursor aliases", type(getCursorPos) == "function" and type(setCursorPos) == "function" and
        type(input.getCursorPos) == "function" and type(input.setCursorPos) == "function")
    check("input extended", type(input.isAnyKeyDown) == "function" and
        type(input.getDownKeys) == "function" and type(input.isAnyKeyDown()) == "boolean" and
        type(input.getDownKeys()) == "table")
    check("window/cursor/camera state", type(isWindowFocused()) == "boolean" and
        input.isWindowFocused() == isWindowFocused() and
        type(isCursorVisible()) == "boolean" and type(input.isCursorVisible()) == "boolean" and
        type(camera.is_free()) == "boolean" and camera.is_free() == false)
    local down, pressed, released = input.keyState(0x41)
    check("keyState types", type(down) == "boolean" and type(pressed) == "boolean" and
        type(released) == "boolean")
    local md, mp, mr = input.mouseButtonState("left")
    check("mouseButtonState types", type(md) == "boolean" and type(mp) == "boolean" and
        type(mr) == "boolean")

    check("scm.count", type(scm.count) == "number" and scm.count > 1000, scm.count)
    local desc = scm.describe("get_char_coordinates")
    check("scm.describe", desc ~= nil and desc.name == "get_char_coordinates" and
        desc.outputCount == 3 and desc.outputs and desc.outputs[1] and
        desc.outputs[1].name == "x", desc and (desc.inputCount .. "/" .. desc.outputCount))
    local desc2 = scm.describe(0x0043)
    check("scm.describe opcode", desc2 ~= nil and desc2.name == "get_char_coordinates")
    local desc3, err3 = scm.describe("no_such_scm_command")
    check("scm.describe unknown", desc3 == nil and type(err3) == "string")
    local desc4, err4 = scm.describe({ name = "also_missing" })
    local desc5, err5 = scm.describe()
    check("scm.describe invalid input", desc4 == nil and err4 == "unknown SCM command: also_missing" and
        desc5 == nil and type(err5) == "string", tostring(err4) .. "/" .. tostring(err5))
    local list = scm.find("wanted", 50)
    check("scm.find", type(list) == "table" and #list > 0 and list[1].name ~= nil, #list)

    local ok, x, y, z = scm.invokeSafe("get_char_coordinates", getPlayerChar())
    check("scm.invokeSafe", ok == true and type(x) == "number" and type(y) == "number" and
        type(z) == "number", tostring(ok) .. " " .. tostring(x))
    local invOk, invMoney = scm.invokeSafe("store_score", getPlayerChar())
    check("scm.invoke direct", invOk == true and type(invMoney) == "number")
    local ok2, err2 = scm.invokeSafe("definitely_not_a_command")
    check("scm.invokeSafe unknown", ok2 == false and type(err2) == "string")
    local ok3, money = scm.safe.store_score(getPlayerChar())
    check("scm.safe.store_score", ok3 == true and type(money) == "number")

    local memBuf = memory.alloc(16)
    local memOk = memBuf ~= nil and memory.write(memBuf, -1, 4) == true and
        memory.read(memBuf, 4) == 4294967295 and memory.setint32(memBuf, -2) == true and
        memory.getint32(memBuf) == 4294967294
    local patternOk = false
    if memBuf then
        memory.writeBytes(memBuf, string.char(0x48, 0x40, 0x8B, 0xFF))
        local foundExact = memory.find("48 40 8B", memBuf, memBuf + 4)
        local foundHi = memory.find("48 4?", memBuf, memBuf + 4)
        local foundLo = memory.find("?0", memBuf, memBuf + 4)
        local noMatch = memory.find("48 5?", memBuf, memBuf + 4)
        local foundConcat = memory.find("4840??", memBuf, memBuf + 4)
        patternOk = foundExact == memBuf and foundHi == memBuf and foundLo == memBuf + 1 and
            noMatch == nil and foundConcat == memBuf
    end
    local ffiOk = false
    if memBuf then
        local ffi = require("ffi")
        local cdataAddr = ffi.cast("uint64_t", memBuf)
        local ptrAddr = ffi.cast("void*", memBuf)
        local okPtr, ptrErr = pcall(function()
            assert(memory.write(cdataAddr, 0x11223344, 4) == true)
            assert(memory.read(cdataAddr, 4) == 0x11223344)
            assert(memory.getint32(cdataAddr) == 0x11223344)
            assert(memory.setint32(cdataAddr, 0x55667788) == true)
            assert(memory.getint32(cdataAddr) == 0x55667788)
            assert(memory.getfloat(cdataAddr) ~= nil)
            assert(memory.writeString(ptrAddr, "abc", true) == true)
            assert(memory.readString(ptrAddr, 8) == "abc")
        end)
        if not okPtr then print("API_TEST_FFI_ERR " .. tostring(ptrErr)) end
        ffiOk = okPtr
    end
    local emptyWriteOk = false
    if memBuf then
        memory.writeString(memBuf, "xyz", true)
        emptyWriteOk = memory.writeString(memBuf, "", true) == true and
            memory.readString(memBuf, 8) == "" and
            memory.writeBytes(memBuf, "", false) == true and
            memory.writeString(0, "", true) == false
    end
    if memBuf then memory.free(memBuf) end
    check("memory negative writes", memOk)
    check("memory empty writes", emptyWriteOk)
    check("memory FFI cdata addresses", ffiOk)
    check("memory pattern nibble wildcards", patternOk)
    local bigBuf = memory.alloc(5 * 1024 * 1024)
    local chunkOk = false
    if bigBuf then
        local boundary = 4 * 1024 * 1024
        memory.writeBytes(bigBuf + boundary - 2, string.char(0xAA, 0xBB, 0xCC, 0xDD))
        local found = memory.find("AA BB CC DD", bigBuf, bigBuf + 5 * 1024 * 1024)
        chunkOk = found == bigBuf + boundary - 2
        memory.free(bigBuf)
    end
    check("memory scan across chunk boundary", chunkOk)
    local protBuf = memory.alloc(32)
    local protOk = false
    if protBuf then
        memory.writeBytes(protBuf, "protect-test", false)
        local changed, oldProt = memory.protect(protBuf, 32, "r")
        local readable = memory.readString(protBuf, 32) == "protect-test" and
            memory.readBytes(protBuf, 4) == "prot"
        local restored = type(oldProt) == "number" and memory.protect(protBuf, 32, oldProt) == true
        protOk = changed == true and type(oldProt) == "number" and readable and restored
        memory.free(protBuf)
    end
    check("memory.protect", protOk)

    local hookCode = memory.alloc(16)
    local hookOk = false
    local hookDetail = nil
    if hookCode then
        memory.writeBytes(hookCode, string.char(0xB8, 0x2A, 0x00, 0x00, 0x00, 0xC3, 0x90, 0x90, 0x90, 0x90))
        local rawResult = memory.call(hookCode)
        local ffiLib = require("ffi")
        local cdataCall = memory.call(ffiLib.cast("void*", hookCode))
        local hookCalls = 0
        local hookMode = 0
        local hid, herr = memory.hook(hookCode, function(original, a, b, c, d, e, f)
            hookCalls = hookCalls + 1
            if hookMode == 1 then return 77 end
            if hookMode == 2 then return original(a, b, c, d, e, f) + 1 end
            if hookMode == 3 then return false end
            return nil
        end)
        local dupId, dupErr = memory.hook(hookCode, function(original) return nil end)
        local stats0 = hid and memory.hookStats(hid) or nil
        local callOverride = false
        local callOriginal = false
        local callPassthrough = false
        local callDisabled = false
        local callBoolFalse = false
        local callAfterUnhook = false
        local stats1, stats2, orig = nil, nil, nil
        if hid then
            hookMode = 1; callOverride = memory.call(hookCode) == 77
            hookMode = 2; callOriginal = memory.call(hookCode) == 43
            hookMode = 0; callPassthrough = memory.call(hookCode) == 42
            hookMode = 3; callBoolFalse = memory.call(hookCode) == 0
            orig = memory.callOriginal(hid, 0, 0, 0, 0, 0, 0)
            memory.hookEnabled(hid, false)
            local before = hookCalls
            callDisabled = memory.call(hookCode) == 42 and hookCalls == before
            memory.hookEnabled(hid, true)
            stats1 = memory.hookStats(hid)
            memory.unhook(hid)
            callAfterUnhook = memory.call(hookCode) == 42
            stats2 = memory.hookStats(hid)
        end
        hookOk = rawResult == 42 and cdataCall == 42 and hid ~= nil and dupId == nil and
            type(dupErr) == "string" and stats0 ~= nil and stats0.target == hookCode and
            callOverride and callOriginal and callPassthrough and callBoolFalse and orig == 42 and
            callDisabled and stats1 ~= nil and stats1.calls == 4 and stats1.skipped == 0 and
            stats1.errors == 0 and stats2 == nil and callAfterUnhook
        hookDetail = tostring(rawResult) .. "/" .. tostring(hid) .. "/" .. tostring(dupErr) ..
            "/" .. tostring(stats1 and stats1.calls)
        if dupId then memory.unhook(dupId) end
        memory.free(hookCode)
    end
    check("memory.hook lifecycle", hookOk, hookDetail)

    local mx = input.getMousePos()
    check("input.getMousePos", mx == nil or type(mx) == "number")

    local iniData = {
        title = "  spaced  ", number = 12.5, enabled = true,
        ignoredFn = function() end, nested = { x = 1 },
        section = { a = "text", b = 42, c = false, bad = {}, fn = function() end },
    }
    local iniSaved = inicfg.save(iniData, "zz_api_test.ini")
    local iniLoaded = inicfg.load({ title = "default", section = { a = "x", extra = "keep" } }, "zz_api_test.ini")
    local iniOk = iniSaved == true and iniLoaded ~= nil and iniLoaded.title == "  spaced  " and
        iniLoaded.number == 12.5 and iniLoaded.enabled == true and
        iniLoaded.ignoredFn == nil and
        iniLoaded.section and iniLoaded.section.a == "text" and iniLoaded.section.b == 42 and
        iniLoaded.section.c == false and iniLoaded.section.extra == "keep" and
        iniLoaded.section.bad == nil and iniLoaded.section.fn == nil
    local configFile = getConfigDirectory() .. "\\zz_api_test.ini"
    os.remove(configFile)
    check("inicfg roundtrip", iniOk)
    local nestedName = "zz_api_test_sub/nested.ini"
    local nestedSaved = inicfg.save({ value = "nested" }, nestedName)
    local nestedLoaded = inicfg.load({}, nestedName)
    local configDir = getConfigDirectory()
    local nestedPath = configDir .. "\\zz_api_test_sub\\nested.ini"
    local nestedOk = nestedSaved == true and nestedLoaded ~= nil and nestedLoaded.value == "nested"
    os.remove(nestedPath)
    local lfsApi = require("lfs")
    if lfsApi then lfsApi.rmdir(configDir .. "\\zz_api_test_sub") end
    check("inicfg nested path", nestedOk and doesDirectoryExist(configDir .. "\\zz_api_test_sub") == false)

    local consoleOk, consoleOut = console.exec("echo API_TEST_CONSOLE_PROBE")
    local consoleVerOk, consoleVer = console.exec("version")
    check("console library", type(console) == "table" and console.is_open() == false and
        consoleOk == true and type(consoleOut) == "string" and
        consoleOut:find("API_TEST_CONSOLE_PROBE", 1, true) ~= nil and
        consoleVerOk == true and consoleVer:find("MoonLoader", 1, true) ~= nil,
        tostring(consoleOk) .. ":" .. tostring(consoleOut))

    local removed = removeEventHandler("onScriptMessage", function() end)
    check("removeEventHandler missing", removed == 0, removed)

    local eventCalls = 0
    local function handler() eventCalls = eventCalls + 1 end
    addEventHandler("onScriptMessage", handler)
    print("API_TEST event probe")
    local callsBefore = eventCalls
    local removed2 = removeEventHandler("onScriptMessage", handler)
    print("API_TEST event probe after")
    check("event handler add/remove", callsBefore >= 1 and removed2 == 1 and eventCalls == callsBefore,
        tostring(callsBefore) .. "/" .. tostring(removed2) .. "/" .. tostring(eventCalls))

    local embeddedOk = false
    local libErr = nil
    local okLibs, errLibs = pcall(function()
        local lfs = require("lfs")
        local cjson = require("cjson")
        local lpeg = require("lpeg")
        local bit = require("bit")
        local ffi = require("ffi")
        local jit = require("jit")
        local socketHttp = require("socket.http")
        assert(type(socketHttp) == "table" and type(socketHttp.request) == "function", "socket.http " .. type(socketHttp))
        local ltn12 = require("ltn12")
        assert(type(ltn12) == "table" and type(ltn12.pump) == "table" and
            type(ltn12.pump.step) == "function", "ltn12 " .. type(ltn12))
        local ssl = require("ssl")
        assert(type(ssl) == "table", "ssl " .. type(ssl))
        assert(type(lfs.currentdir) == "function" and lfs.attributes(getScriptsDirectory()) ~= nil)
        assert(cjson.decode(cjson.encode({ a = 1, b = "x" })).b == "x")
        assert(lpeg.match(lpeg.P("abc"), "abcdef") == 4)
        assert(bit.band(0xF0, 0x3C) == 0x30)
        assert(ffi.sizeof("int") == 4)
        assert(type(jit.status) == "function")
    end)
    if not okLibs then libErr = errLibs end
    local socketOk, socket = pcall(require, "socket.core")
    embeddedOk = okLibs and socketOk and type(socket) == "table"
    check("embedded libraries", embeddedOk,
        tostring(okLibs) .. "/" .. tostring(socketOk) .. "/" .. tostring(libErr))

    local scriptsPath = getScriptsDirectory() .. "\\"
    local moduleFile = scriptsPath .. "zz_test_module.lua"
    local mfh = io.open(moduleFile, "wb")
    if mfh then mfh:write("return { value = 42 }\n"); mfh:close() end
    local mod = require("zz_test_module")
    check("require user module", type(mod) == "table" and mod.value == 42, mod and mod.value)
    os.remove(moduleFile)

    local bmpPath = scriptsPath .. "zz_test_image.bmp"
    local bmpFile = io.open(bmpPath, "wb")
    if bmpFile then
        bmpFile:write("BM" .. string.char(58, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0,
            40, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 24, 0, 0, 0, 0, 0, 4, 0, 0, 0,
            19, 11, 0, 0, 19, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0))
        bmpFile:close()
    end
    local fontPath = nil
    for _, candidate in ipairs({ "Z:\\usr\\share\\fonts\\TTF\\DejaVuSansMono.ttf",
        "C:\\Windows\\Fonts\\arial.ttf", "C:\\Windows\\Fonts\\cour.ttf" }) do
        if doesFileExist(candidate) then fontPath = candidate; break end
    end
    local imageId, imageOk, imageErr, badImageOk = nil, false, nil, false
    local fontId, fontOk, fontErr = nil, false, nil
    local drawCalls = 0
    local imguiDrawErr = nil
    imgui.on_draw(function()
        drawCalls = drawCalls + 1
        local visible = imgui.begin_window("API Test Window", imgui.window_flags.no_title_bar)
        local ok, err = pcall(function()
            if not imageId and not imageErr then
                local id, iw, ih = imgui.load_image(bmpPath)
                if id then
                    imageId = id
                    imageOk = (iw == 1 and ih == 1) and
                        imgui.image(id, 16, 16, 1, 1, 1, 1) == true and
                        imgui.draw_image(id, 0, 0, 16, 16, 1, 1, 1, 1) == true
                    local badId, badErr = imgui.load_image(bmpPath .. ".missing")
                    badImageOk = badId == nil and type(badErr) == "string"
                else
                    imageErr = tostring(iw)
                end
            end
            if fontPath and not fontId and not fontErr then
                local id, ferr = imgui.load_font(fontPath, 16)
                if id then
                    fontId = id
                    fontOk = imgui.push_font(id) == true
                    imgui.pop_font()
                else
                    fontErr = tostring(ferr)
                end
            end
            local tx, ty = imgui.calc_text_size("hello")
            assert(type(tx) == "number" and type(ty) == "number" and tx > 0 and ty > 0)
            local io = imgui.get_io()
            assert(type(io.mouse_pos) == "table" and type(io.display_size) == "table" and
                type(io.delta_time) == "number" and type(io.want_capture_mouse) == "boolean")
            imgui.text("API test")
            imgui.text_colored("colored", 1, 0, 0, 1)
            imgui.bullet_text("bullet")
            imgui.separator()
            imgui.same_line()
            local st = imgui.slider_int("slider", 1, 0, 2)
            local btn = imgui.button("button")
            local ck, ckChanged = imgui.checkbox("checkbox", false)
            local sf, sfChanged = imgui.slider_float("sf", 0.5, 0.0, 1.0)
            local df, dfChanged = imgui.drag_float("df", 0.5, 0.01, 0.0, 1.0)
            local di, diChanged = imgui.drag_int("di", 1, 1, 0, 10)
            local it, itChanged = imgui.input_text("it", "abc", 32)
            local im, imChanged = imgui.input_multiline("im", "line", 64, 100, 40)
            local ii, iiChanged = imgui.input_int("ii", 5)
            local ifl, iflChanged = imgui.input_float("ifl", 1.5)
            local combo = imgui.combo("combo", 1, { "a", "b" })
            local cr2, cg2, cb2, ceChanged = imgui.color_edit3("col", 1.0, 0.0, 0.0)
            imgui.progress_bar(0.5, 100, 10)
            imgui.collapsing_header("header")
            local hovered = imgui.is_item_hovered()
            local clicked = imgui.is_item_clicked()
            imgui.push_item_width(100)
            imgui.pop_item_width()
            assert(type(ck) == "boolean" and type(ckChanged) == "boolean" and type(sf) == "number")
            assert(type(sfChanged) == "boolean" and type(df) == "number" and type(dfChanged) == "boolean")
            assert(type(di) == "number" and type(diChanged) == "boolean" and it == "abc" and type(itChanged) == "boolean")
            assert(im == "line" and type(imChanged) == "boolean" and type(ii) == "number" and type(iiChanged) == "boolean")
            assert(type(ifl) == "number" and type(iflChanged) == "boolean" and combo == 1)
            assert(type(cr2) == "number" and type(cg2) == "number" and type(cb2) == "number" and type(ceChanged) == "boolean")
            assert(type(hovered) == "boolean" and type(clicked) == "boolean")
            local w, h = imgui.get_window_pos()
            local ws, hs = imgui.get_window_size()
            local aw, ah = imgui.get_content_region_avail()
            local cx, cy = imgui.get_cursor_pos()
            imgui.set_cursor_pos(cx, cy)
            imgui.dummy(1, 1)
            local active = imgui.is_item_active()
            local collapsed = imgui.is_window_collapsed()
            assert(type(st) == "number" and type(btn) == "boolean")
            assert(type(w) == "number" and type(h) == "number" and type(ws) == "number" and type(hs) == "number")
            assert(type(aw) == "number" and type(ah) == "number" and type(cx) == "number" and type(cy) == "number")
            assert(type(active) == "boolean" and type(collapsed) == "boolean")
            if visible then
                imgui.draw_line(0, 0, 20, 20, 1, 1, 1, 1)
                imgui.draw_rect(0, 0, 20, 20, 0, 1, 0, 1)
                imgui.draw_rect_filled(2, 2, 10, 10, 0, 0, 1, 1)
                imgui.draw_text(5, 5, "txt", 1, 1, 1, 1, 16)
            end
        end)
        imgui.end_window()
        if not ok and imguiDrawErr == nil then imguiDrawErr = tostring(err) end
    end)
    local threadRuns = 0
    local th = lua_thread.create(function()
        threadRuns = 1
        wait(80)
        threadRuns = 2
    end)
    wait(300)
    check("imgui.on_draw from coroutine", drawCalls > 0, drawCalls)
    local outOfFrameOk, outOfFrameErr = pcall(imgui.text, "outside")
    check("imgui API inside draw", imguiDrawErr == nil and imgui.is_ready() == true,
        tostring(imguiDrawErr))
    check("imgui image/font", imageOk and imageErr == nil and badImageOk and
        (fontPath == nil or (fontOk and fontErr == nil)),
        tostring(imageId) .. "/" .. tostring(imageErr) .. "/" .. tostring(fontId) .. "/" .. tostring(fontErr))
    os.remove(bmpPath)
    check("imgui API outside draw rejected", outOfFrameOk == false and type(outOfFrameErr) == "string",
        tostring(outOfFrameOk))
    local clearCalls = 0
    imgui.clear_draw()
    imgui.on_draw(function() clearCalls = clearCalls + 1 end)
    wait(150)
    local clearGrew = clearCalls > 0
    imgui.clear_draw()
    local clearFrozen = clearCalls
    wait(150)
    local clearStayed = clearCalls == clearFrozen
    imgui.on_draw(function() end)
    wait(80)
    check("imgui clear_draw/re-register", clearGrew and clearStayed,
        tostring(clearCalls) .. "/" .. tostring(clearFrozen))
    check("lua_thread coroutine", threadRuns == 2, threadRuns)
    wait(60)
    local deadThreadOk = th:status() == "dead"
    th:terminate()
    local parkedThread = lua_thread.create(function() wait(10000) end)
    wait(50)
    parkedThread:terminate()
    wait(80)
    local terminatedStatus = parkedThread:status()
    parkedThread:terminate()
    check("thread handle lifecycle", deadThreadOk and terminatedStatus == "dead",
        tostring(deadThreadOk) .. "/" .. tostring(terminatedStatus))
    local parkStage = 0
    local parked = lua_thread.create(function()
        parkStage = 1
        wait(-1)
        parkStage = 2
    end)
    wait(60)
    local parkedStatus = parked:status()
    parked:resume()
    wait(80)
    check("thread wait(-1)/resume", parkStage == 2 and parkedStatus == "paused" and
        parked:status() == "dead", tostring(parkStage) .. "/" .. tostring(parkedStatus) .. "/" .. tostring(parked:status()))

    local me = thisScript()
    local scripts = script.list()
    check("script library", type(scripts) == "table" and #scripts >= 1 and me ~= nil and
        type(me.name) == "string" and script.find("API Test") ~= nil and script.get(me.id) ~= nil and
        me:isValid() == true)

    local victimFile = scriptsPath .. "zz_victim.lua"
    local victimLoadMarker = scriptsPath .. "zz_victim_load.tmp"
    local victimExitMarker = scriptsPath .. "zz_victim_exit.tmp"
    os.remove(victimLoadMarker)
    os.remove(victimExitMarker)
    local vfh = io.open(victimFile, "wb")
    if vfh then
        vfh:write("local function mark(name)\n" ..
            "  local f = io.open(getScriptsDirectory() .. \"\\\\\" .. name, \"wb\")\n" ..
            "  if f then f:write(\"1\"); f:close() end\n" ..
            "end\n" ..
            "function onScriptLoad(s) mark(\"zz_victim_load.tmp\") end\n" ..
            "function onExitScript() mark(\"zz_victim_exit.tmp\") end\n" ..
            "function main()\n  while true do wait(100) end\nend\n")
        vfh:close()
    end
    local terminated = nil
    local function onTerminate(target, reason)
        if target and target.name == "zz_victim" then terminated = { target.id, reason } end
    end
    addEventHandler("onScriptTerminate", onTerminate)
    local victim = script.load("zz_victim.lua")
    check("script.load", victim ~= nil and victim.name == "zz_victim" and
        victim.filename == "zz_victim.lua" and victim:isValid() == true)
    local victimLoadedOk = false
    if victim then
        wait(120)
        victimLoadedOk = doesFileExist(victimLoadMarker)
        victim:pause()
        check("script.pause", victim.status == "paused", tostring(victim.status))
        victim:resume()
        check("script.resume", victim.status == "running", tostring(victim.status))
        victim:unload()
        wait(200)
        check("script.unload/onScriptTerminate", victim:isValid() == false and terminated ~= nil and
            terminated[1] == victim.id and terminated[2] == false,
            tostring(terminated and terminated[1]) .. "/" .. tostring(victim.id) .. "/" .. tostring(terminated and terminated[2]))
        check("onScriptLoad/onExitScript events", victimLoadedOk and doesFileExist(victimExitMarker),
            tostring(victimLoadedOk) .. "/" .. tostring(doesFileExist(victimExitMarker)))
    end
    removeEventHandler("onScriptTerminate", onTerminate)
    os.remove(victimFile)
    os.remove(victimLoadMarker)
    os.remove(victimExitMarker)

    local victim2File = scriptsPath .. "zz_victim2.lua"
    local v2f = io.open(victim2File, "wb")
    if v2f then
        v2f:write("script_name(\"zz_victim2\")\nfunction main()\n  while true do wait(100) end\nend\n")
        v2f:close()
    end
    local victim2 = script.load("zz_victim2.lua")
    if victim2 then wait(100) end
    local unloadOk, unloadOut = console.exec("unload zz_victim2")
    if victim2 then wait(250) end
    check("console.unload deferred", victim2 ~= nil and unloadOk == true and
        tostring(unloadOut):find("Unloaded script", 1, true) ~= nil and victim2:isValid() == false,
        tostring(unloadOk) .. "/" .. tostring(victim2 and victim2:isValid()))
    os.remove(victim2File)

    testReloadAndDeps(scriptsPath, check)
    testSharedState(check)
    testGameplayEvents(check)
    testEntityObjects(check)

    local th, tm = getTimeOfDay()
    local gth, gtm = game.getTimeOfDay()
    check("getTimeOfDay", type(th) == "number" and type(tm) == "number" and
        type(gth) == "number" and type(gtm) == "number" and
        th >= 0 and th <= 23 and tm >= 0 and tm <= 59 and
        gth >= 0 and gth <= 23 and gtm >= 0 and gtm <= 59,
        tostring(th) .. ":" .. tostring(tm) .. "/" .. tostring(gth) .. ":" .. tostring(gtm))
    local setTimeOk = game.setTimeOfDay(th, tm)
    local th2, tm2 = getTimeOfDay()
    check("game.setTimeOfDay", setTimeOk == true and th2 == th and tm2 == tm,
        tostring(setTimeOk) .. "/" .. tostring(th2) .. ":" .. tostring(tm2))
    check("hud toggles", type(hud) == "table" and hud.setVisible(true) == true and
        hud.setRadarVisible(true) == true)
    store_weather()
    local forceOk = game.forceWeather(5)
    local releaseOk = game.releaseWeather()
    restore_weather()
    check("game weather controls", forceOk == true and releaseOk == true,
        tostring(forceOk) .. "/" .. tostring(releaseOk))

    local pzx, pzy, pzz = getPlayerPos()
    local zoneName = pzx and game.getZoneName(pzx, pzy, pzz) or nil
    local zoneGlobal = pzx and getZoneName(pzx, pzy, pzz) or nil
    local playerZone = getPlayerZone()
    local zoneInvokeOk, zoneInvokeName = nil, nil
    if pzx then zoneInvokeOk, zoneInvokeName = scm.invokeSafe("get_name_of_zone", pzx, pzy, pzz) end
    check("game.getZoneName", type(zoneName) == "string" and #zoneName > 0 and zoneGlobal == zoneName and
        playerZone == zoneName and player.getZone() == zoneName, tostring(zoneName))
    check("scm string output", zoneInvokeOk == true and type(zoneInvokeName) == "string" and
        zoneInvokeName == zoneName, tostring(zoneInvokeName))

    local workDir = getWorkingDirectory()
    local gameDir = getGameDirectory()
    local scriptsDir = getScriptsDirectory()
    local configDir = getConfigDirectory()
    local pluginDir = getPluginDirectory()
    local mlVersion = getMoonloaderVersion()
    check("directory helpers", type(workDir) == "string" and type(gameDir) == "string" and
        type(scriptsDir) == "string" and type(configDir) == "string" and #workDir > 0 and #gameDir > 0,
        tostring(workDir) .. "|" .. tostring(scriptsDir))
    check("plugin directory/version", type(pluginDir) == "string" and doesDirectoryExist(pluginDir) == true and
        type(mlVersion) == "string" and mlVersion:match("^%d+%.%d+%.%d+$") ~= nil,
        tostring(pluginDir) .. "|" .. tostring(mlVersion))
    check("doesDirectoryExist", doesDirectoryExist(gameDir) == true and
        doesDirectoryExist(scriptsDir) == true and doesDirectoryExist(gameDir .. "\\__nope__") == false)
    local testFile = scriptsDir .. "\\__ml_exists_test.tmp"
    local fh = io.open(testFile, "w")
    if fh then fh:write("x"); fh:close() end
    check("doesFileExist", doesFileExist(testFile) == true and
        doesFileExist(scriptsDir) == false and doesFileExist(scriptsDir .. "\\__nope__.tmp") == false)
    os.remove(testFile)

    local sw, sh = getScreenResolution()
    local isw, ish = input.getScreenResolution()
    check("getScreenResolution", type(sw) == "number" and type(sh) == "number" and
        sw > 0 and sh > 0 and sw == isw and sh == ish, tostring(sw) .. "x" .. tostring(sh))

    local hour, minute = game.getTimeOfDay()
    check("game.getTimeOfDay", type(hour) == "number" and type(minute) == "number" and
        hour >= 0 and hour <= 23 and minute >= 0 and minute <= 59, tostring(hour) .. ":" .. tostring(minute))

    local wanted = player.getWantedLevel()
    local currentWanted = getPlayerWantedLevel()
    check("setMaxWantedLevel aliases", type(setMaxWantedLevel) == "function" and
        type(player.setMaxWantedLevel) == "function" and type(game.setMaxWantedLevel) == "function")
    check("player.isWantedLevelGreater", type(player.isWantedLevelGreater) == "function" and
        isPlayerWantedLevelGreater(currentWanted + 1) == false and
        player.isWantedLevelGreater(currentWanted + 1) == false)
    local playerCar = getPlayerCar()
    check("getPlayerCar type", playerCar == nil or type(playerCar) == "number")
    check("player.isInCar", type(isPlayerInCar(12345)) == "boolean" and
        player.isInCar(12345) == isPlayerInCar(12345) and
        type(getPlayerChar()) == "number" and type(isCharInAnyCar(getPlayerChar())) == "boolean")
    check("char conditions", type(char.isOnScreen(getPlayerChar())) == "boolean" and
        type(char.isShooting(getPlayerChar())) == "boolean" and
        type(char.isStopped(getPlayerChar())) == "boolean" and
        type(char.isInControl(getPlayerChar())) == "boolean" and
        type(char.isInWater(getPlayerChar())) == "boolean" and
        type(char.isDrowning(getPlayerChar())) == "boolean" and
        type(char.isOnFire(getPlayerChar())) == "boolean" and
        type(char.isDucking(getPlayerChar())) == "boolean" and
        type(char.isInCar(getPlayerChar(), getPlayerChar())) == "boolean" and
        type(char.isInModel(getPlayerChar(), 0)) == "boolean" and
        type(char.isModel(getPlayerChar(), 0)) == "boolean")
    check("player global aliases", type(getPlayerWantedLevel) == "function" and
        type(setPlayerWantedLevel) == "function" and type(clearPlayerWantedLevel) == "function" and
        type(getPlayerCurrentWeapon) == "function" and type(getPlayerAmmoInWeapon) == "function" and
        type(hasPlayerWeapon) == "function" and type(getCharCurrentWeapon) == "function" and
        type(getCharAmmoInWeapon) == "function" and type(hasCharWeapon) == "function" and
        getPlayerWantedLevel() == player.getWantedLevel() and
        getCharCurrentWeapon(getPlayerChar()) == char.getCurrentWeapon(getPlayerChar()))
    check("player.getWantedLevel", type(wanted) == "number", wanted)
    check("player API functions", type(player.giveWeapon) == "function" and
        type(player.removeWeapons) == "function" and type(player.setCurrentWeapon) == "function" and
        type(player.setWantedLevel) == "function" and type(player.clearWantedLevel) == "function" and
        type(player.increaseMaxHealth) == "function" and type(player.increaseMaxArmour) == "function")
    check("weapon/car API functions", type(player.getCurrentWeapon) == "function" and
        type(player.getAmmoInWeapon) == "function" and type(player.hasWeapon) == "function" and
        type(char.getCurrentWeapon) == "function" and type(char.getAmmoInWeapon) == "function" and
        type(char.hasWeapon) == "function" and type(car.getColours) == "function" and
        type(car.setColours) == "function" and type(car.isModel) == "function")
    local curWeapon = player.getCurrentWeapon()
    local hasZero = player.hasWeapon(0)
    check("player weapon reads", type(curWeapon) == "number" and type(hasZero) == "boolean",
        tostring(curWeapon) .. "/" .. tostring(hasZero))
    local ppx, ppy, ppz = getPlayerPos()
    local onScreen = ppx and game.isPointOnScreen(ppx, ppy, ppz, 1.0) or nil
    check("game.isPointOnScreen", type(onScreen) == "boolean", tostring(onScreen))

    check("char API functions", type(char.setMaxHealth) == "function" and
        type(char.giveWeapon) == "function" and type(char.removeWeapons) == "function" and
        type(char.setFrozen) == "function")
    check("game API extra", type(game.isModelLoaded) == "function" and
        type(game.markModelAsNoLongerNeeded) == "function" and type(game.playSoundAt) == "function")
    local gx, gy, gz = getPlayerPos()
    local groundZ = gx and getGroundZ(gx, gy, gz) or nil
    local gameTimer = getGameTimer()
    check("game timer/groundZ", type(gameTimer) == "number" and gameTimer >= 0 and
        type(groundZ) == "number", tostring(gameTimer) .. "/" .. tostring(groundZ))
    local modelLoaded = game.isModelLoaded(0)
    check("game.isModelLoaded", type(modelLoaded) == "boolean", modelLoaded)

    local px2, py2, pz2 = getPlayerPos()
    if px2 then
        local handle = blip.addForCoord(px2, py2, pz2)
        check("blip.addForCoord", handle ~= nil)
        if handle then
            check("blip setters", blip.setColor(handle, 0) and blip.setScale(handle, 1) and
                blip.setDimmed(handle, false) and blip.setDisplay(handle, 0))
            check("blip.remove", blip.remove(handle))
        end
    else
        check("blip.addForCoord", false, "no player pos")
    end

    local path = package.path or ""
    check("package.path scripts", path:find("scripts", 1, true) ~= nil, path)

    local badObject, badObjectErr = object.create(0, 0, 0, 0)
    check("object.create invalid model", badObject == nil and type(badObjectErr) == "string",
        tostring(badObject) .. "/" .. tostring(badObjectErr))
    check("object API", type(object) == "table" and type(object.create) == "function" and
        type(object.delete) == "function" and type(object.getPos) == "function" and
        type(object.setPos) == "function" and type(object.setVelocity) == "function" and
        type(object.getHealth) == "function" and type(object.setHealth) == "function" and
        type(object.isInWater) == "function" and type(object.isAlive) == "function" and
        object.exists(0xFFFF) == false)

    local ppx3, ppy3, ppz3 = getPlayerPos()
    if ppx3 then
        local pickupHandle = pickup.createMoney(ppx3 + 2.0, ppy3 + 2.0, ppz3, 1)
        check("pickup.createMoney", pickupHandle ~= nil)
        if pickupHandle then
            check("pickup.hasBeenCollected", type(pickup.hasBeenCollected(pickupHandle)) == "boolean")
            check("pickup.remove", pickup.remove(pickupHandle) == true)
        end
    end
    local badPickup, badPickupErr = pickup.create(0, 0, 0, 0, 0)
    local badPickupAmmo, badPickupAmmoErr = pickup.createWithAmmo(0, 0, 0, 0, 0, 0)
    check("pickup invalid model", badPickup == nil and type(badPickupErr) == "string" and
        badPickupAmmo == nil and type(badPickupAmmoErr) == "string",
        tostring(badPickupErr) .. "/" .. tostring(badPickupAmmoErr))
    check("pickup API", type(pickup) == "table" and type(pickup.create) == "function" and
        type(pickup.createWithAmmo) == "function" and type(pickup.addBlip) == "function")

    check("spawn API functions", type(globals) == "nil" and type(car.create) == "function" and
        type(car.spawn) == "function" and type(char.create) == "function" and
        type(char.spawn) == "function" and type(game.loadModel) == "function" and
        type(spawnCar) == "function" and type(spawnChar) == "function")
    check("game.loadModel", game.loadModel(270, 3000) == true)
    local badCar, badErr = car.create(0, 0, 0, 0)
    check("car.create invalid model", badCar == nil and type(badErr) == "string", badErr)
    local px4, py4, pz4 = getPlayerPos()
    if px4 then
        local carHandle, carErr = car.create(270, px4 + 4.0, py4 + 4.0, pz4, 90.0)
        check("car.create", carHandle ~= nil, carErr)
        if carHandle then
            check("car.create exists/model", car.exists(carHandle) and car.getModel(carHandle) == 270)
            check("car.isModel", car.isModel(carHandle, 270) == true and
                car.isModel(carHandle, 271) == false)
            local primary, secondary = car.getColours(carHandle)
            check("car colours", type(primary) == "number" and type(secondary) == "number" and
                car.setColours(carHandle, primary, secondary) == true,
                tostring(primary) .. "/" .. tostring(secondary))
            local h = car.getHeading(carHandle)
            check("car.create heading", type(h) == "number", h)
            local maxHealth = car.getMaxHealth(carHandle)
            local setMaxOk = type(maxHealth) == "number" and maxHealth > 0 and
                car.setMaxHealth(carHandle, maxHealth) == true
            check("car max health", setMaxOk, tostring(maxHealth))
            local carDriver = car.getDriver(carHandle)
            local carPassenger = car.getPassenger(carHandle, 0)
            local passengers = car.getPassengerCount(carHandle)
            local maxPassengers = car.getMaxPassengerCount(carHandle)
            check("car occupants", carDriver == nil and carPassenger == nil and
                type(passengers) == "number" and passengers == 0 and
                type(maxPassengers) == "number" and maxPassengers >= 0,
                tostring(carDriver) .. "/" .. tostring(carPassenger) .. "/" ..
                tostring(passengers) .. "/" .. tostring(maxPassengers))
            check("car conditions", car.isDead(carHandle) == false and
                type(car.isOnScreen(carHandle)) == "boolean" and
                type(car.isOnFire(carHandle)) == "boolean" and
                type(car.isUpsidedown(carHandle)) == "boolean" and
                type(car.isStuck(carHandle)) == "boolean" and
                type(car.isVisiblyDamaged(carHandle)) == "boolean" and
                type(car.isInWater(carHandle)) == "boolean" and
                type(car.isStopped(carHandle)) == "boolean" and
                type(car.isInAir(carHandle)) == "boolean")
            check("car.create cleanup", car.delete(carHandle))
        end
        local charHandle, charErr = char.create(14, px4 + 3.0, py4 + 3.0, pz4, 4, 180.0)
        check("char.create", charHandle ~= nil, charErr)
        if charHandle then
            check("char.create exists", char.exists(charHandle))
            local gave = char.giveWeapon(charHandle, 22, 30)
            local has = char.hasWeapon(charHandle, 22)
            local cur = char.getCurrentWeapon(charHandle)
            local ammo = char.getAmmoInWeapon(charHandle, 22)
            local removed = char.removeWeapons(charHandle)
            check("char weapons", gave == true and has == true and type(cur) == "number" and
                type(ammo) == "number" and removed == true,
                tostring(gave) .. "/" .. tostring(has) .. "/" .. tostring(cur) .. "/" .. tostring(ammo) .. "/" .. tostring(removed))
            check("char.create cleanup", char.delete(charHandle))
        end
    end

    check("mission API", type(mission) == "table" and type(mission.canPlayerStart) == "function" and
        type(mission.isMissionScript) == "function" and type(mission.registerPassed) == "function" and
        type(mission.setTotalMissions) == "function" and type(mission.loadText) == "function")
    local missionScript = mission.isMissionScript()
    local canStart = mission.canPlayerStart(getPlayerChar())
    check("mission reads", type(missionScript) == "boolean" and type(canStart) == "boolean",
        tostring(missionScript) .. "/" .. tostring(canStart))

    check("audio API", type(audio) == "table" and type(audio.playAt) == "function" and
        type(audio.playContinuous) == "function" and type(audio.stop) == "function" and
        type(audio.getRadioChannel) == "function" and type(audio.loadMissionAudio) == "function" and
        type(audio.clearMissionAudio) == "function")
    local radio = audio.getRadioChannel()
    local freeSlot = audio.getFreeMissionAudioSlot()
    local busyCount = audio.getMissionAudioBusyCount()
    local loaded0 = audio.hasMissionAudioLoaded(0)
    check("audio reads", type(radio) == "number" and type(freeSlot) == "number" and
        type(busyCount) == "number" and type(loaded0) == "boolean",
        tostring(radio) .. "/" .. tostring(freeSlot) .. "/" .. tostring(busyCount))

    check("interior API", type(interior) == "table" and type(interior.getRadius) == "function" and
        type(interior.getPosition) == "function")
    local ir = interior.getRadius(0)
    local ix, iy, iz = interior.getPosition(0)
    check("interior reads", (ir == nil or type(ir) == "number") and
        (ix == nil or (type(ix) == "number" and type(iy) == "number" and type(iz) == "number")),
        tostring(ir) .. "/" .. tostring(ix))

    check("performance stats reset", game.resetPerformanceStats() == true)
    wait(350)
    local perf = game.getPerformanceStats()
    check("performance stats API", type(perf) == "table" and
        type(perf.tickCount) == "number" and perf.tickCount > 0 and
        type(perf.tickAvgMs) == "number" and type(perf.tickMaxMs) == "number" and
        type(perf.gameplayPollCount) == "number" and perf.gameplayPollCount > 0 and
        type(perf.gameplayPollAvgMs) == "number" and type(perf.scmInvokeCount) == "number" and
        type(perf.trackedPeds) == "number" and type(perf.trackedVehicles) == "number",
        tostring(perf.tickCount) .. "/" .. tostring(perf.gameplayPollCount) .. "/" .. tostring(perf.scmInvokeAvgMs))

    local saveAccepted = game.saveGame(7)
    check("game.saveGame accepted", saveAccepted == true and game.getSaveStatus() == "pending",
        tostring(saveAccepted) .. "/" .. tostring(game.getSaveStatus()))
    local saveStart = getTickCount()
    while game.getSaveStatus() == "pending" and getTickCount() - saveStart < 5000 do
        wait(50)
    end
    check("game.saveGame status", game.getSaveStatus() == "saved", game.getSaveStatus())
    wait(300)
    check("onSaveGame event", lifecycle.save >= 1 and lifecycle.saveSlot == 7,
        tostring(lifecycle.save) .. "/" .. tostring(lifecycle.saveSlot))
    check("game.getSaveDirectory", type(game.getSaveDirectory()) == "string" and #game.getSaveDirectory() > 0,
        game.getSaveDirectory())
    check("save slot edge cases", game.isSaveSlotValid(-1) == false and game.isSaveSlotValid(8) == false and
        game.getSaveSlotInfo(99) == nil and game.deleteSaveSlot(99) == false)
    check("game.cancelSaveGame", pcall(function() game.cancelSaveGame() end) and
        type(game.getSaveStatus()) == "string", game.getSaveStatus())
    check("game.skipIntro", game.skipIntro() == true)
    local savedInfo = game.getSaveSlotInfo(7)
    check("saved slot visible", game.isSaveSlotValid(7) == true and type(savedInfo) == "table" and
        savedInfo.exists == true and savedInfo.valid == true and savedInfo.size > 0 and
        savedInfo.modified > 0, tostring(savedInfo and savedInfo.size))
    check("deleteSaveSlot", game.deleteSaveSlot(7) == true and game.isSaveSlotValid(7) == false and
        game.getSaveSlotInfo(7).exists == false and game.deleteSaveSlot(7) == false)

    local queued = game.loadSave(0)
    local pendingStatus = game.getLoadStatus()
    game.cancelLoadSave()
    check("game load queue/cancel", queued == true and pendingStatus == "pending" and
        game.getLoadStatus() == "idle", tostring(queued) .. "/" .. tostring(pendingStatus) .. "/" .. tostring(game.getLoadStatus()))

    local frok = player.setFastReload(true)
    local irok = player.setInfiniteSprint(true)
    local cok = player.setControlEnabled(true)
    player.setFastReload(false)
    player.setInfiniteSprint(false)
    check("player toggles", frok and irok and cok,
        tostring(frok) .. "/" .. tostring(irok) .. "/" .. tostring(cok))
    print("API_TEST_DONE errors=" .. errors)
    wait(300)
end
