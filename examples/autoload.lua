-- Auto-load a save slot when GTA VCS 20th reaches the main menu.
-- Also skips startup logo/title/legal movies.
-- Set SAVE_SLOT to the zero-based slot (0 = GTAVCSsf1.b, first save).
script_name("Auto Load Save")
script_author("0xcds4r")
script_version("1.3")
script_description("Automatically loads the selected save slot on startup")

local SAVE_SLOT = 0

function main()
    if type(game) == "table" and type(game.skipIntro) == "function" then
        game.skipIntro()
    elseif memory and memory.base() and not game.isGameLoaded() then
        memory.write(memory.base() + 0x1B513D3, 1, 1)
    end

    if isPlayerPlaying() or (type(game.isGameLoaded) == "function" and game.isGameLoaded()) then
        print("Auto Load Save: game already running, skipping")
        return
    end

    if type(game.loadSave) ~= "function" then
        print("Auto Load Save: game.loadSave API is unavailable")
        return
    end

    if not game.loadSave(SAVE_SLOT) then
        print("Auto Load Save: failed to queue load for slot " .. tostring(SAVE_SLOT))
        return
    end

    local started = getTickCount()
    while not game.isGameLoaded() do
        local status = game.getLoadStatus()
        if status == "no_valid_save" or status == "failed" then
            print("Auto Load Save: load failed (" .. status .. "), slot " .. tostring(SAVE_SLOT))
            return
        end
        if getTickCount() - started > 120000 then
            print("Auto Load Save: timeout waiting for load (" .. tostring(status) .. ")")
            return
        end
        wait(250)
    end
    print("Auto Load Save: save loaded")
end
