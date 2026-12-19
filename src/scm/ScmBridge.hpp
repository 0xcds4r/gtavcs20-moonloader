#pragma once

#include <cstddef>
#include <cstdint>

struct lua_State;

namespace moonloader {

class LuaScript;

struct ScmCommandInfo {
    uint16_t opcode;
    uint16_t outputMask;
    const char* name;
    const char* args;
    const char* types;
};

class ScmBridge {
public:
    static bool Initialize(uintptr_t gameBase);
    static bool IsAvailable();
    static uintptr_t ScriptSpaceBase();
    static uint32_t ScriptSpaceSize();
    static void BindLua(lua_State* state, LuaScript& script);
    static int LuaDispatch(lua_State* state);
    static int LuaMakeInt(lua_State* state);
    static int LuaMakeFloat(lua_State* state);
    static int LuaScriptSpace(lua_State* state);

private:
    static int InputCount(const ScmCommandInfo& info);
};

} // namespace moonloader
