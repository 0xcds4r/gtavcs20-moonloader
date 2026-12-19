-- Example: LuaJIT FFI and JIT status.
script_name("LuaJIT FFI Example")
script_author("0xcds4r")

local ffi = require("ffi")
ffi.cdef[[
typedef unsigned long DWORD;
DWORD GetTickCount(void);
]]

function main()
    print(string.format("runtime: %s", jit.version))
    local on = jit.status()
    print("jit.status() = " .. tostring(on))
    print(string.format("GetTickCount() = %u", ffi.C.GetTickCount()))
    wait(-1)
end
