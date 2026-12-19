-- Auto-load a save slot when GTA VCS 20th reaches the main menu.
-- Also skips startup logo/title/legal movies.
-- Set SAVE_SLOT to the zero-based slot (0 = GTAVCSsf1.b, first save).
script_name("Auto Load Save")
script_author("0xcds4r")
script_version("1.2")
script_description("Automatically loads the selected save slot on startup")

local SAVE_SLOT = 0

local VCS = {
    gbNoMovies      = 0x1B513D3,  -- skip startup legal/logo/title movies
    frontendIdle    = 0x69A7C0,   -- rsFRONTENDIDLE handler (main thread, every menu tick)
    checkSlot       = 0x880A40,   -- validates slot, sets load path at 0x142547BF0
    doSettings      = 0x6032A0,   -- DoSettingsBeforeStartingAGame(this)
    menuManager     = 0x19B5EF0,  -- FrontEndMenuManager object
    menuActive      = 0x19B5F34,  -- +0x44 m_bMenuActive
    wantToRestart   = 0x19B5F35,  -- +0x45 m_bWantToRestart
    wantToLoad      = 0x19B5F38,  -- +0x48 m_bWantToLoad
    gameNotLoaded   = 0x19B5F68,  -- +0x78 m_bGameNotLoaded
    gameState       = 0x25499C4,  -- GS_FRONTEND == 7
    saveDir         = 0x25479B0,  -- "..\GTA Vice City Stories User Files\GTAVCSsf"
}

local state = {
    hook = nil,
    base = nil,
    ticks = 0,
    triggered = false,
    failed = false,
}

local function onFrontendIdle(original, a, b, c, d, e, f)
    if state.triggered or state.failed then return nil end
    local base = state.base

    -- Wait until the main menu is actually active in the frontend state.
    if memory.read(base + VCS.gameState, 4) ~= 7 then return nil end
    if memory.read(base + VCS.menuActive, 1) == 0 then return nil end

    state.ticks = state.ticks + 1
    if state.ticks < 30 then return nil end
    local sinceFirst = state.ticks - 30
    if sinceFirst % 30 ~= 0 then return nil end

    local dir = memory.readString(base + VCS.saveDir, 260)
    if not dir or #dir == 0 or not dir:find("GTAVCSsf", 1, true) then
        return nil
    end

    local ok = memory.call(base + VCS.checkSlot, SAVE_SLOT)
    if ok == 1 then
        -- Same sequence as the menu's Load Game action:
        -- DoSettingsBeforeStartingAGame() then m_bWantToLoad = true.
        memory.call(base + VCS.doSettings, base + VCS.menuManager)
        if memory.read(base + VCS.wantToRestart, 1) == 0 then
            memory.write(base + VCS.wantToRestart, 1, 1)
        end
        if memory.write(base + VCS.wantToLoad, 1, 1) then
            state.triggered = true
            print(string.format("Auto Load Save: loading slot %d", SAVE_SLOT))
        else
            state.failed = true
            print("Auto Load Save: failed to set m_bWantToLoad")
        end
    elseif ok ~= nil then
        if state.ticks > 600 then
            state.failed = true
            print(string.format("Auto Load Save: no valid save in slot %d", SAVE_SLOT))
        end
    end
    return nil
end

function main()
    state.base = memory.base()
    if not state.base then
        print("Auto Load Save: game base not found")
        return
    end

    -- Skip the startup legal/logo/title movies before the main loop reaches them.
    if type(game) == "table" and type(game.skipIntro) == "function" then
        game.skipIntro()
    else
        memory.write(state.base + VCS.gbNoMovies, 1, 1)
    end

    if isPlayerPlaying() then
        print("Auto Load Save: game already running, skipping")
        return
    end

    local id, err = memory.hook(state.base + VCS.frontendIdle, onFrontendIdle)
    if not id then
        print("Auto Load Save: hook failed: " .. tostring(err))
        return
    end
    state.hook = id

    while not state.triggered and not state.failed do
        wait(100)
    end

    if state.triggered then
        local waited = 0
        while not isPlayerPlaying() and waited < 60000 do
            wait(250)
            waited = waited + 250
        end
        if isPlayerPlaying() then
            print("Auto Load Save: save loaded")
        else
            print("Auto Load Save: load was triggered, but game did not start playing")
        end
    end

    if state.hook then
        memory.unhook(state.hook)
        state.hook = nil
    end
end

function onExitScript()
    if state.hook then
        memory.unhook(state.hook)
        state.hook = nil
    end
end
