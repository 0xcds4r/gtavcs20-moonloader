-- Example: MoonLoader-style game API and VCS pointers/offsets.
script_name("Game API Example")
script_author("0xcds4r")

function main()
    while true do
        wait(2000)
        if isPlayerPlaying() then
            local x, y, z = getPlayerPos()
            local handle = getPlayerChar()
            local pointer = getPlayerPed()
            print(string.format("player %.1f %.1f %.1f handle=%s ptr=%s",
                x or 0, y or 0, z or 0, tostring(handle), tostring(pointer)))
            print("health", getPlayerHealth(), "armour", getPlayerArmour(), "money", getPlayerMoney())
            print("onFoot", isPlayerOnFoot(), "inCar", isPlayerInAnyCar(), "timer", getGameTimer())
            local car = getPlayerCar()
            if car and car ~= 0 then
                local cx, cy, cz = getCarPos(car)
                print(string.format("car %s at %.1f %.1f %.1f", tostring(car), cx or 0, cy or 0, cz or 0))
            end
        end
    end
end
