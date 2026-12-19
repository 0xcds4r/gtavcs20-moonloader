-- VCS 20th Anniversary fix/tweak menu (F6).
script_name("VCS 20th Fix Menu")
script_author("0xcds4r")
script_version("0.1")
script_description("Tweak menu for VCS 20th Anniversary (F6)")

local VK_F6 = 0x75

local S = {
    open = false,
    hideHud = false,
    hideRadar = false,
    radiosity = false,
    radiosityStrength = 0.55,
    scanlines = false,
    cameraZoom = false,
    zoomValue = 100,
    fastReload = false,
    infiniteSprint = false,
}

local applied = {
    hud = 1,
    radar = 1,
    zoom = nil,
}

local function queueApply()
    -- SCM-вызовы делаются из main(), не из ImGui callback.
end

local COL = {
    pink = { 1.0, 0.36, 0.62 },
    cyan = { 0.30, 0.92, 0.86 },
    gold = { 1.0, 0.78, 0.35 },
    green = { 0.45, 1.0, 0.72 },
    dim = { 0.60, 0.64, 0.78 },
}

imgui.on_draw(function()
    -- PS2/radiosity-like post overlay
    if S.radiosity then
        local io = imgui.get_io()
        local w, h = io.display_size[1], io.display_size[2]
        local a = S.radiosityStrength
        -- тёплый PS2-подобный грейдинг: золотистый свет сверху, холодный низ
        imgui.draw_rect_filled_gradient(0, 0, w, h * 0.55,
            1.0, 0.62, 0.28, 0.20 * a, 1.0, 0.36, 0.18, 0.03 * a, true)
        imgui.draw_rect_filled_gradient(0, h * 0.45, w, h * 0.55,
            0.12, 0.28, 0.52, 0.02 * a, 0.06, 0.14, 0.34, 0.20 * a, true)
        -- лёгкая тёплая вуаль по всему экрану
        imgui.draw_rect_filled(0, 0, w, h, 1.0, 0.55, 0.25, 0.06 * a)
        -- виньетка по краям
        local edge = math.min(w, h) * 0.20
        imgui.draw_rect_filled_gradient(0, 0, w, edge, 0, 0, 0, 0.42 * a, 0, 0, 0, 0, true)
        imgui.draw_rect_filled_gradient(0, h - edge, w, edge, 0, 0, 0, 0, 0, 0, 0, 0.42 * a, true)
        imgui.draw_rect_filled_gradient(0, 0, edge, h, 0, 0, 0, 0.36 * a, 0, 0, 0, 0, false)
        imgui.draw_rect_filled_gradient(w - edge, 0, edge, h, 0, 0, 0, 0, 0, 0, 0, 0.36 * a, false)
    end
    if S.scanlines then
        local io = imgui.get_io()
        local w, h = io.display_size[1], io.display_size[2]
        for y = 0, h - 1, 4 do
            imgui.draw_line(0, y, w, y, 0, 0, 0, 0.08, 1.0)
        end
    end

    if not S.open then return end

    imgui.set_next_window_pos(110, 90, imgui.cond.first_use_ever)
    if imgui.begin_window("VCS 20th — Fix Menu##vcsfix", imgui.window_flags.always_auto_resize) then
        imgui.text_colored("VCS 20TH — FIX / TWEAK MENU", COL.pink[1], COL.pink[2], COL.pink[3], 1.0)
        imgui.text_colored("F6 — close · changes apply instantly", COL.cyan[1], COL.cyan[2], COL.cyan[3], 0.9)
        imgui.separator()

        imgui.text_colored("HUD", COL.gold[1], COL.gold[2], COL.gold[3], 1.0)
        S.hideHud = imgui.checkbox("Hide standard HUD", S.hideHud)
        S.hideRadar = imgui.checkbox("Hide radar", S.hideRadar)
        imgui.separator()

        imgui.text_colored("PS2 / RADIOSITY LOOK", COL.gold[1], COL.gold[2], COL.gold[3], 1.0)
        S.radiosity = imgui.checkbox("Warm PS2 color grade + vignette", S.radiosity)
        S.radiosityStrength = imgui.slider_float("Effect strength", S.radiosityStrength, 0.1, 1.0)
        S.scanlines = imgui.checkbox("Scanlines (CRT)", S.scanlines)
        imgui.separator()

        imgui.text_colored("GAMEPLAY", COL.gold[1], COL.gold[2], COL.gold[3], 1.0)
        S.fastReload = imgui.checkbox("Fast reload", S.fastReload)
        S.infiniteSprint = imgui.checkbox("Infinite sprint stamina", S.infiniteSprint)
        imgui.end_window()
    end
end)

local function applyState()
    if not isPlayerPlaying() then return end
    local hud = S.hideHud and 0 or 1
    if hud ~= applied.hud then
        pcall(display_hud, hud)
        applied.hud = hud
    end
    local radar = S.hideRadar and 0 or 1
    if radar ~= applied.radar then
        pcall(display_radar, radar)
        applied.radar = radar
    end
    local pchar = getPlayerChar()
    if pchar then
        if applied.fastReload ~= S.fastReload then
            pcall(set_player_fast_reload, pchar, S.fastReload)
            applied.fastReload = S.fastReload
        end
        if applied.infiniteSprint ~= S.infiniteSprint then
            pcall(set_player_never_gets_tired, pchar, S.infiniteSprint)
            applied.infiniteSprint = S.infiniteSprint
        end
    end
end

function main()
    print("VCS 20th Fix Menu loaded: press F6")
    while true do
        wait(150)
        if isKeyPressed(VK_F6) then
            S.open = not S.open
            imgui.set_input_capture(S.open)
            if S.open then setCursorVisible(true) else setCursorVisible(false) end
        end
        applyState()
    end
end

function onExitScript()
    pcall(display_hud, 1)
    pcall(display_radar, 1)
    local pchar = getPlayerChar()
    if pchar then
        pcall(set_player_fast_reload, pchar, false)
        pcall(set_player_never_gets_tired, pchar, false)
    end
end
