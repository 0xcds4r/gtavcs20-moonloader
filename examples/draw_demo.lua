-- Пример возможностей отрисовки поверх экрана (F10 — открыть/закрыть).
script_name("Draw Demo")
script_author("0xcds4r")
script_version("1.0")
script_description("ImGui draw list primitives demo")

local VK_F10 = 0x79
local open = false
local t = 0

imgui.on_draw(function()
    if not open then return end
    t = t + 1
    local io = imgui.get_io()
    local sw, sh = io.display_size[1], io.display_size[2]
    local cx, cy = sw * 0.5, sh * 0.5
    local pulse = 0.6 + 0.4 * math.sin(t * 0.06)

    -- Gradient panel
    imgui.draw_rect_filled_gradient(cx - 240, cy - 170, 480, 340,
        0.10, 0.04, 0.18, 0.72, 0.04, 0.12, 0.20, 0.72, true)
    imgui.draw_rect(cx - 240, cy - 170, 480, 340, 1.0, 0.36, 0.62, 0.9, 2.0, 12.0)

    -- Title
    imgui.draw_text_centered(cx, cy - 140, "DRAW LIST DEMO", 0.30, 0.92, 0.86, 1.0, 24.0)

    -- Primitives
    imgui.draw_line(cx - 200, cy - 90, cx - 120, cy - 20, 0.45, 1.0, 0.72, 1.0, 4.0)
    imgui.draw_circle(cx - 60, cy - 60, 34, 1.0, 0.36, 0.62, 1.0, 4.0)
    imgui.draw_circle_filled(cx + 15, cy - 60, 26, 1.0, 0.78, 0.35, 0.55 * pulse + 0.35)
    imgui.draw_ellipse(cx + 100, cy - 60, 42, 22, 0.72, 0.52, 1.0, 1.0, 3.0, 0.0, 32)
    imgui.draw_ellipse_filled(cx - 100, cy + 10, 32, 14, 0.30, 0.92, 0.86, 0.45, 0.4)

    -- N-gons and triangle
    imgui.draw_ngon(cx - 20, cy + 45, 30, 6, 0.45, 1.0, 0.72, 1.0, 3.0)
    imgui.draw_ngon_filled(cx + 60, cy + 45, 24, 5, 1.0, 0.36, 0.62, 0.7)
    imgui.draw_triangle_filled(cx + 150, cy + 15, cx + 115, cy + 75, cx + 185, cy + 75, 1.0, 0.78, 0.35, 0.8)

    -- Polyline and bezier
    imgui.draw_polyline({
        { cx - 200, cy + 70 }, { cx - 160, cy + 110 }, { cx - 120, cy + 80 },
        { cx - 80, cy + 115 }, { cx - 40, cy + 75 },
    }, 0.30, 0.92, 0.86, 1.0, 3.0, false)
    imgui.draw_bezier_cubic(cx - 20, cy + 95, cx + 30, cy + 40, cx + 90, cy + 150, cx + 160, cy + 95,
        1.0, 0.36, 0.62, 1.0, 3.0, 32)
    imgui.draw_bezier_quadratic(cx - 180, cy + 130, cx - 130, cy + 95, cx - 80, cy + 130,
        1.0, 0.78, 0.35, 1.0, 2.0, 24)

    -- Arc
    imgui.draw_arc(cx + 180, cy - 120, 34, 200, 340, 1.0, 0.36, 0.62, 1.0, 4.0, 32)

    -- Clipped text block
    imgui.push_clip_rect(cx - 230, cy + 120, 260, 30)
    imgui.draw_text(cx - 220, cy + 122, "Clipped text: 0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ", 0.96, 0.97, 1.0, 0.9, 15.0)
    imgui.pop_clip_rect()

    -- Measure text
    local w, h = imgui.measure_text("F10 — close", 14.0)
    imgui.draw_text(cx + 230 - w, cy + 140, "F10 — close", 0.60, 0.64, 0.78, 1.0, 14.0)

    -- Mouse indicator
    imgui.draw_circle_filled(io.mouse_pos[1], io.mouse_pos[2], 4, 0.30, 0.92, 0.86, 0.9)
end)

function main()
    print("Draw Demo loaded: press F10")
    while true do
        wait(50)
        if isKeyPressed(VK_F10) then
            open = not open
            imgui.set_input_capture(open)
        end
    end
end
