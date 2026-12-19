-- Example: ImGui overlay with cached game data and input/cursor helpers.
script_name("ImGui Example")
script_author("0xcds4r")

local enabled = true
local speed = 1.0
local count = 0
local text = "hello"
local playerPos = nil

imgui.on_draw(function()
    if imgui.begin_window("ImGui Example", imgui.window_flags.always_auto_resize) then
        imgui.text("LuaJIT + ImGui")
        imgui.text(string.format("jit: %s", jit.version))

        enabled = imgui.checkbox("Enabled", enabled)
        speed = imgui.slider_float("Speed", speed, 0.0, 10.0)
        text = imgui.input_text("Text", text)

        if imgui.button("Click me") then
            count = count + 1
        end
        imgui.same_line()
        imgui.text(string.format("Clicks: %d", count))

        if playerPos then
            imgui.text(string.format("Player: %.1f %.1f %.1f", playerPos.x, playerPos.y, playerPos.z))
        else
            imgui.text("Player unavailable (load a save)")
        end

        local io = imgui.get_io()
        imgui.text(string.format("Mouse: %.0f, %.0f  wheel: %.0f", io.mouse_pos[1], io.mouse_pos[2], io.mouse_wheel))
        imgui.end_window()
    end
end)

function main()
    local nextPoll = 0
    while true do
        wait(100)
        local now = getTickCount()
        if now >= nextPoll then
            nextPoll = now + 500
            if isPlayerPlaying() then
                local x, y, z = getPlayerPos()
                playerPos = x and { x = x, y = y, z = z } or nil
            else
                playerPos = nil
            end
        end
    end
end
