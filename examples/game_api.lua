-- Example: MoonLoader-style game API (without SA-MP).
script_name("Game API Example")
script_author("0xcds4r")

function main()
    while true do
        wait(500)
        if isPlayerPlaying() then
            local x, y, z = getPlayerPos()
            local handle = getPlayerChar()
            print(string.format("player %.1f %.1f %.1f handle=%s", x, y, z, tostring(handle)))
            print("health", getPlayerHealth(), "armour", getPlayerArmour(), "money", getPlayerMoney())
            print("onFoot", isPlayerOnFoot(), "inCar", isPlayerInAnyCar(), "timer", getGameTimer())
            local car = getPlayerCar()
            if car and car ~= 0 then
                print("car", car, "pos", getCarPos(car))
            end
        end
    end
end
