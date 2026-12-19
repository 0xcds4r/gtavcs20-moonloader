-- CamHunt-style free camera for GTA VCS20 MoonLoader (F5).
-- WASD — fly, Q/E — down/up, Shift — boost, mouse — look, wheel — speed, F5 — toggle.
script_name("CamHunt Free Camera")
script_author("0xcds4r")
script_version("1.2")
script_description("CamHack/CamHunt-style free camera (F5)")

local VK_F5 = 0x74
local KEYS = {
    forward = 0x57, back = 0x53, left = 0x41, right = 0x44,
    up = 0x51, down = 0x45, boost = 0x10, boost2 = 0xA0, boost3 = 0xA1,
}

local cam = {
    active = false,
    x = 0, y = 0, z = 0,
    yaw = 0, pitch = 0,
    speed = 12.0,
    sensitivity = 0.0022,
    lastTime = 0,
    centerX = 640, centerY = 360,
    mouseReady = false,
    useApi = false,
}

local pendingWheel = 0

local function keyDown(vk)
    return isKeyDown(vk)
end

local function applyCamera()
    if not cam.active then return end
    pcall(camera.set_free, cam.x, cam.y, cam.z, math.deg(cam.yaw), math.deg(cam.pitch))
end

local function enterCamera()
    if not isPlayerPlaying() then return end
    local px, py, pz = getPlayerPos()
    if not px then return end
    local heading = 0
    local ok, h = pcall(getPlayerHeading)
    if ok and h then heading = h end
    cam.yaw = math.rad(heading or 0)
    cam.pitch = -0.12
    local cp = math.cos(cam.pitch)
    local fx = -math.sin(cam.yaw) * cp
    local fy = math.cos(cam.yaw) * cp
    cam.x = px - fx * 5.0
    cam.y = py - fy * 5.0
    cam.z = pz + 2.0
    cam.lastTime = getTickCount() / 1000.0
    cam.mouseReady = false
    cam.centerX = math.floor((cam.centerX or 640))
    cam.centerY = math.floor((cam.centerY or 360))
    pendingWheel = 0
    cam.active = true
    if type(setGameInputBlocked) == "function" then setGameInputBlocked(true) end
    local pchar = getPlayerChar()
    if pchar then pcall(freeze_char_position, pchar, true) end
    applyCamera()
    setCursorVisible(false)
end

local function exitCamera()
    if not cam.active then return end
    cam.active = false
    pcall(camera.disable_free)
    if type(setGameInputBlocked) == "function" then setGameInputBlocked(false) end
    local pchar = getPlayerChar()
    if pchar then pcall(freeze_char_position, pchar, false) end
    setCursorVisible(false)
end

imgui.on_draw(function()
    local io = imgui.get_io()
    if io and io.display_size and io.display_size[1] > 100 then
        cam.centerX = io.display_size[1] * 0.5
        cam.centerY = io.display_size[2] * 0.5
    end
    if cam.active and io and io.mouse_wheel and io.mouse_wheel ~= 0 then
        pendingWheel = pendingWheel + io.mouse_wheel
    end
end)

local function updateCamera()
    if not cam.active then return end
    local now = getTickCount() / 1000.0
    local dt = now - cam.lastTime
    if dt < 0 then dt = 0.008 end
    if dt > 0.1 then dt = 0.1 end
    cam.lastTime = now

    local moved = false
    if pendingWheel ~= 0 then
        cam.speed = cam.speed * (1.15 ^ pendingWheel)
        if cam.speed < 1.0 then cam.speed = 1.0 end
        if cam.speed > 300.0 then cam.speed = 300.0 end
        pendingWheel = 0
        moved = true
    end

    local mx, my = getMousePos()
    if mx and my then
        if not cam.mouseReady then
            cam.mouseReady = true
            setMousePos(math.floor(cam.centerX), math.floor(cam.centerY))
        else
            local dx = mx - cam.centerX
            local dy = my - cam.centerY
            setMousePos(math.floor(cam.centerX), math.floor(cam.centerY))
            if dx > -250 and dx < 250 and dy > -250 and dy < 250 then
                if dx ~= 0 or dy ~= 0 then
                    -- accumulate fractional movement for smoothness
                    cam.yaw = cam.yaw - dx * cam.sensitivity
                    cam.pitch = cam.pitch - dy * cam.sensitivity
                    moved = true
                end
            end
            if cam.pitch > 1.45 then cam.pitch = 1.45 end
            if cam.pitch < -1.45 then cam.pitch = -1.45 end
        end
    end

    local speed = cam.speed
    if keyDown(KEYS.boost) or keyDown(KEYS.boost2) or keyDown(KEYS.boost3) then
        speed = speed * 3.0
    end
    local cp = math.cos(cam.pitch)
    local fx = -math.sin(cam.yaw) * cp
    local fy = math.cos(cam.yaw) * cp
    local fz = math.sin(cam.pitch)
    local rx = fy
    local ry = -fx
    local moveF = (keyDown(KEYS.forward) and 1 or 0) - (keyDown(KEYS.back) and 1 or 0)
    local moveR = (keyDown(KEYS.right) and 1 or 0) - (keyDown(KEYS.left) and 1 or 0)
    local moveU = (keyDown(KEYS.up) and 1 or 0) - (keyDown(KEYS.down) and 1 or 0)
    if moveF ~= 0 or moveR ~= 0 or moveU ~= 0 then
        cam.x = cam.x + (fx * moveF + rx * moveR) * speed * dt
        cam.y = cam.y + (fy * moveF + ry * moveR) * speed * dt
        cam.z = cam.z + (fz * moveF + moveU) * speed * dt
        moved = true
    end
    if moved then applyCamera() end
end

function main()
    print("CamHunt Free Camera loaded: press F5")
    while true do
        wait(5)
        if isKeyPressed(VK_F5) then
            if cam.active then exitCamera() else enterCamera() end
        end
        if cam.active then
            updateCamera()
        end
    end
end

function onExitScript()
    if cam.active then
        pcall(camera.disable_free)
        if type(setGameInputBlocked) == "function" then setGameInputBlocked(false) end
        local pchar = getPlayerChar()
        if pchar then pcall(freeze_char_position, pchar, false) end
        setCursorVisible(false)
    end
end
