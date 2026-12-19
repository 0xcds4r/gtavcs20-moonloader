-- Example: bundled libraries — cjson, lpeg, lfs, socket (press F8 in game).
script_name("Bundled Libraries Example")
script_author("0xcds4r")

local VK_F8 = 0x77

function main()
    print("Libraries Example: press F8")
    while true do
        wait(100)
        if isKeyPressed(VK_F8) then
            local ok, res = pcall(function()
                local cjson = require("cjson")
                local lpeg = require("lpeg")
                local lfs = require("lfs")
                local socket = require("socket")
                local json = cjson.encode({ ok = true, answer = 42 })
                local parsed = cjson.decode(json)
                local m = lpeg.match(lpeg.P("VCS") * lpeg.R("09")^1, "VCS20")
                return string.format("json=%s answer=%s lpeg=%s cwd=%s socket=%s",
                    json, tostring(parsed.answer), tostring(m), tostring(lfs.currentdir()), socket._VERSION)
            end)
            print("Libraries result:", res)
        end
    end
end
