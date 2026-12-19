-- Example: SCM commands are exposed as regular Lua functions.
-- Colliding names are also available via the `scm` table (e.g. scm.print).
script_name("SCM Example")
script_author("0xcds4r")

function main()
    print("Total SCM commands are available globally and in the scm table")

    local x, y, z = getPlayerPos()
    if not x then
        print("Load a save first")
        return
    end

    request_model(270)          -- Infernus
    load_all_models_now()
    wait(1000)

    local car = create_car(270, x + 4.0, y, z)
    if car and car ~= 0 then
        set_car_heading(car, 90.0)
        local cx, cy, cz = get_car_coordinates(car)
        print(string.format("car 0x%x at %.1f %.1f %.1f", car, cx, cy, cz))
        wait(2000)
        delete_car(car)
    end
    wait(-1)
end
