script_name("Events Observer")
script_author("0xcds4r")
script_description("Logs MoonLoader events for manual testing (move autoload.lua away first)")

local windowMessageCount = 0
local loggedWindowMessages = 0

local function describeScript(value)
    if value == nil then return "nil" end
    if type(value) == "table" then
        return tostring(value.name) .. "#" .. tostring(value.id)
    end
    return tostring(value)
end

local function logEvent(name, ...)
    local parts = { ... }
    for i = 1, #parts do parts[i] = tostring(parts[i]) end
    print("EVENT " .. name .. (#parts > 0 and (" :: " .. table.concat(parts, " / ")) or ""))
end

function onScriptLoad(script)
    logEvent("onScriptLoad", describeScript(script))
end

function onScriptTerminate(script, reason)
    logEvent("onScriptTerminate", describeScript(script), reason)
end

function onSystemInitialized()
    logEvent("onSystemInitialized")
end

function onScriptMessage(message, script)
    if message:sub(1, 6) ~= "EVENT " then
        logEvent("onScriptMessage", describeScript(script), message)
    end
end

function onSystemMessage(message, messageType)
    logEvent("onSystemMessage", message, messageType)
end

function onExitScript(quitGame)
    logEvent("onExitScript", quitGame)
end

function onQuitGame()
    logEvent("onQuitGame")
end

function onStartNewGame()
    logEvent("onStartNewGame")
end

function onLoadGame()
    logEvent("onLoadGame")
end

function onSaveGame(slot)
    logEvent("onSaveGame", slot)
end

function onWindowMessage(msg, wparam, lparam)
    windowMessageCount = windowMessageCount + 1
    if loggedWindowMessages < 5 then
        loggedWindowMessages = loggedWindowMessages + 1
        logEvent("onWindowMessage", msg, wparam, lparam)
    end
end

addEventHandler("onWindowMessage", function(msg)
    if windowMessageCount % 25 == 0 then
        print("EVENT onWindowMessage total :: " .. windowMessageCount .. " last=" .. tostring(msg))
    end
end)

function main()
    print("EVENT observer ready: start a New Game, load a save, or save to a free slot (e.g. 7)")
    while true do
        wait(1000)
    end
end
