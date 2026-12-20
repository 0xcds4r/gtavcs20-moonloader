script_name("Manual Events")
script_author("0xcds4r")
script_description("Manual runtime checks for gameplay events")

function onWeaponFired(weapon, ammo)
    print("MANUAL_EVENT onWeaponFired weapon=" .. tostring(weapon) .. " ammo=" .. tostring(ammo))
end

function onPlayerWasted()
    print("MANUAL_EVENT onPlayerWasted")
end

function onPlayerRespawn()
    print("MANUAL_EVENT onPlayerRespawn")
end

function onVehicleDestroyed(handle)
    print("MANUAL_EVENT onVehicleDestroyed handle=" .. tostring(handle))
end

function onPedKilled(handle)
    print("MANUAL_EVENT onPedKilled handle=" .. tostring(handle))
end

function onMissionPassed()
    print("MANUAL_EVENT onMissionPassed")
end

function onSaveGame(slot)
    print("MANUAL_EVENT onSaveGame slot=" .. tostring(slot))
end

function onLoadGame()
    print("MANUAL_EVENT onLoadGame")
end

function onStartNewGame()
    print("MANUAL_EVENT onStartNewGame")
end

function onQuitGame()
    print("MANUAL_EVENT onQuitGame")
end

function main()
    print("MANUAL_EVENT observer ready: shoot, die/respawn, save to slot 7, then quit")
    while true do wait(1000) end
end
