script_name("Hello MoonLoader")
script_author("0xcds4r")
script_version("1.0")
script_description("Minimal test script for the VCS MoonLoader plugin")

local ticks = 0
local config = nil

function main()
    print("Hello from Lua! Scripts are running from game/scripts/")
    config = inicfg.load({ enabled = true, greeting = "still alive" }, "hello.ini")
    print("config.enabled = " .. tostring(config.enabled))

    while true do
        wait(2000)
        ticks = ticks + 1
        local x, y, z = getPlayerPos()
        if x then
            print(string.format("tick %d, player = %.1f %.1f %.1f", ticks, x, y, z))
        else
            print(string.format("tick %d, player unavailable", ticks))
        end
    end
end

function onScriptMessage(message, script)
    -- Avoid recursive prints; kept as a demonstration of event handlers.
end

function onExitScript(quitGame)
    print("Hello MoonLoader is exiting (quitGame=" .. tostring(quitGame) .. ")")
end
