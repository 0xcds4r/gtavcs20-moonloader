-- Example: keyboard/mouse reading and cursor control.
-- F6: print mouse position and mouse button states; F9: toggle cursor visibility.
script_name("Input and Cursor Example")
script_author("0xcds4r")

local VK_F6 = 0x75
local VK_F9 = 0x78

function main()
    print("Input Example: F6 = mouse info, F9 = toggle cursor visibility")
    while true do
        wait(50)
        if isKeyPressed(VK_F6) then
            local mx, my = getMousePos()
            print(string.format("mouse pos=%s,%s left=%s right=%s middle=%s",
                tostring(mx), tostring(my),
                tostring(isMouseButtonDown("left")),
                tostring(isMouseButtonDown("right")),
                tostring(isMouseButtonDown("middle"))))
        end
        if isKeyPressed(VK_F9) then
            local visible = isCursorVisible()
            setCursorVisible(not visible)
            print("cursor visible = " .. tostring(not visible))
        end
    end
end
