-- Example: ImGui overlay using the LuaJIT-powered MoonLoader.
script_name("ImGui Example")
script_author("0xcds4r")

local visible = true
local enabled = true
local speed = 1.0
local count = 0
local text = "hello"

imgui.on_draw(function()
    if not visible then return end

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

        local x, y, z = getPlayerPos()
        if x then
            imgui.text(string.format("Player: %.1f %.1f %.1f", x, y, z))
        else
            imgui.text("Player unavailable (load a save)")
        end

        imgui.end_window()
    end
end)

function main()
    while true do
        wait(0)
    end
end
