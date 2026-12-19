#pragma once

struct lua_State;

namespace moonloader {

class LuaScript;

class GameApi {
public:
    static void Bind(lua_State* state, LuaScript& script);
};

} // namespace moonloader
