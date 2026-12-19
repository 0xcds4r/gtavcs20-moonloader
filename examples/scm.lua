-- Example: SCM commands are exposed as regular Lua functions.
-- Colliding names are also available via the `scm` table (e.g. scm.print).
-- Press F7 in game to spawn an Infernus near the player.
script_name("SCM Example")
script_author("0xcds4r")

local VK_F7 = 0x76

function main()
    print("SCM Example: press F7 to spawn Infernus (model 270)")
    while true do
        wait(100)
        if not isPlayerPlaying() then
            wait(400)
        else
            if isKeyPressed(VK_F7) then
                local x, y, z = getPlayerPos()
                if not x then
                    print("Player position unavailable")
                else
                    request_model(270) -- Infernus
                    for _ = 1, 30 do
                        wait(100)
                        if has_model_loaded(270) then break end
                    end
                    local car = create_car(270, x + 4.0, y + 3.0, z)
                    if car and car ~= 0 and car ~= -1 and car ~= 4294967295 then
                        set_car_heading(car, 0.0)
                        local cx, cy, cz = get_car_coordinates(car)
                        print(string.format("car handle=%s at %.1f %.1f %.1f", tostring(car), cx, cy, cz))
                        local blip = add_blip_for_car(car)
                        wait(5000)
                        if blip then remove_blip(blip) end
                        if does_vehicle_exist(car) then delete_car(car) end
                        print("car removed")
                    else
                        print("create_car failed")
                    end
                end
            end
        end
    end
end
