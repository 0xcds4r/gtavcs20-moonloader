#include "LuaState.hpp"
#include "LuaLibraries.hpp"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

namespace moonloader {

LuaState::LuaState() = default;

LuaState::~LuaState()
{
    Close();
}

bool LuaState::Open()
{
    Close();
    state_ = luaL_newstate();
    if (!state_) return false;
    luaL_openlibs(state_);
    RegisterLuaLibraries(state_);
    return true;
}

void LuaState::Close()
{
    if (state_) {
        lua_close(state_);
        state_ = nullptr;
    }
}

bool LuaState::LoadFile(const std::string& path, std::string& error)
{
    if (!state_) {
        error = "Lua state is not initialized";
        return false;
    }
    int status = luaL_loadfile(state_, path.c_str());
    if (status != 0) {
        const char* message = lua_tostring(state_, -1);
        error = message ? message : "unknown Lua load error";
        lua_pop(state_, 1);
        return false;
    }
    return true;
}

bool LuaState::PCall(int argumentCount, int resultCount, std::string& error)
{
    if (!state_) {
        error = "Lua state is not initialized";
        return false;
    }
    int functionIndex = lua_gettop(state_) - argumentCount;
    lua_pushcfunction(state_, &LuaState::Traceback);
    lua_insert(state_, functionIndex);
    int status = lua_pcall(state_, argumentCount, resultCount, functionIndex);
    if (status != 0) {
        const char* message = lua_tostring(state_, -1);
        error = message ? message : "unknown Lua runtime error";
        lua_pop(state_, 1);
        lua_remove(state_, functionIndex);
        return false;
    }
    lua_remove(state_, functionIndex);
    return true;
}

int LuaState::Traceback(lua_State* state)
{
    lua_getglobal(state, "debug");
    if (!lua_istable(state, -1)) {
        lua_pop(state, 1);
        return 1;
    }
    lua_getfield(state, -1, "traceback");
    lua_remove(state, -2);
    if (!lua_isfunction(state, -1)) {
        lua_pop(state, 1);
        return 1;
    }
    lua_pushvalue(state, 1);
    if (lua_pcall(state, 1, 1, 0) != 0) {
        lua_pop(state, 1);
        return 1;
    }
    return 1;
}

} // namespace moonloader
