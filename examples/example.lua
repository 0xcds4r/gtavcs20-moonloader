-- Single reference example for the VCS MoonLoader API.
-- Event handlers below are empty on purpose: they only list the available
-- event names and signatures. Add your own logic where needed.
script_name("MoonLoader Example")
script_author("0xcds4r")
script_version("1.0")
script_description("Event stubs and a LuaJIT FFI example")

local ffi = require("ffi")

ffi.cdef[[
typedef unsigned long DWORD;
DWORD GetTickCount(void);
]]

-- Script lifecycle events

function onScriptLoad(script)
end

function onScriptTerminate(script, reason)
end

function onScriptReload(script)
end

function onSystemInitialized()
end

function onScriptMessage(message, script)
end

function onSystemMessage(message, messageType)
end

function onExitScript(quitGame)
end

function onQuitGame()
end

-- Window messages (WndProc)

function onWindowMessage(message, wparam, lparam)
end

-- Game lifecycle events

function onLoadGame()
end

function onStartNewGame()
end

function onSaveGame(slot)
end

-- Gameplay events

function onPlayerWasted()
end

function onPlayerRespawn()
end

function onWeaponFired(weapon, ammo)
end

function onMissionPassed()
end

function onPedKilled(handle)
end

function onVehicleDestroyed(handle)
end

function onVoiceCommand()
end

-- Main thread: LuaJIT FFI example (call Win32 GetTickCount directly)
function main()
    local ms = ffi.C.GetTickCount()
    print(string.format("MoonLoader example: %s, GetTickCount() = %u", jit.version, ms))
    wait(-1)
end
