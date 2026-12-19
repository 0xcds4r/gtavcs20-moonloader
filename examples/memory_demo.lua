-- Example: memory base/module/scan, safe read/write, alloc/free and VCS pointers.
-- Press F5 in game to run the demo. Hooks are shown as a commented snippet below.
script_name("Memory API Example")
script_author("0xcds4r")

local VK_F5 = 0x74

local function runDemo()
    local base = memory.base()
    local mbase, msize = memory.module(nil)
    print(string.format("memory: base=0x%X module=0x%X size=0x%X", base or 0, mbase or 0, msize or 0))
    local found = memory.find("4D 5A", mbase, mbase + 0x1000) -- "MZ" at image base
    print("memory: find MZ =", found and string.format("0x%X", found) or "nil")

    local buf = memory.alloc(256)
    if buf then
        print("alloc", memory.writeString(buf, "vcs memory demo"),
              "read", memory.readString(buf))
        memory.setdouble(buf + 32, 3.5)
        print("double", memory.getdouble(buf + 32), "valid", memory.valid(buf, 16))
        local ok, old = memory.protect(buf, 4096, "rw")
        print("protect", ok, old)
        memory.free(buf)
    end

    local handle = getPlayerChar()
    local ped = handle and char.getPointer(handle)
    if ped then
        local px = memory.getfloat(ped + game.offsets.positionX)
        local py = memory.getfloat(ped + game.offsets.positionY)
        local pz = memory.getfloat(ped + game.offsets.positionZ)
        print(string.format("VCS ped ptr=0x%X pos=%.1f %.1f %.1f", ped, px or 0, py or 0, pz or 0))
    end
end

-- Native hook example (disabled by default; enable only when you know the target):
-- local id = memory.hook(address, function(original, a, b, c, d, e, f)
--     -- return nil to call original(a..f) automatically, or return a number to override the result
--     return original(a, b, c, d, e, f)
-- end)
-- print(memory.hookStats(id).calls)
-- memory.unhook(id)

function main()
    while not isPlayerPlaying() do wait(500) end
    print("Memory Example loaded: press F5 to run memory demo")
    while true do
        wait(100)
        if isKeyPressed(VK_F5) then runDemo() end
    end
end
