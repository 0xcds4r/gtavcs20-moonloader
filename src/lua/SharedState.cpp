#include "SharedState.hpp"

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

namespace moonloader {

namespace {

enum class ValueType { Nil, Boolean, Number, String };

struct Value {
    ValueType type = ValueType::Nil;
    bool boolean = false;
    lua_Number number = 0;
    std::string string;
};

std::mutex g_sharedMutex;
std::unordered_map<std::string, Value> g_sharedValues;

int LuaSharedSet(lua_State* state)
{
    const char* key = luaL_checkstring(state, 1);
    if (!key || !*key) return luaL_error(state, "shared.set: key must be a non-empty string");
    Value value;
    if (lua_isnil(state, 2)) {
        value.type = ValueType::Nil;
    } else if (lua_isboolean(state, 2)) {
        value.type = ValueType::Boolean;
        value.boolean = lua_toboolean(state, 2) != 0;
    } else if (lua_isnumber(state, 2)) {
        value.type = ValueType::Number;
        value.number = lua_tonumber(state, 2);
    } else if (lua_isstring(state, 2)) {
        value.type = ValueType::String;
        size_t length = 0;
        const char* text = lua_tolstring(state, 2, &length);
        value.string.assign(text ? text : "", length);
    } else {
        return luaL_error(state, "shared.set: value must be nil, boolean, number or string");
    }
    {
        std::lock_guard<std::mutex> lock(g_sharedMutex);
        if (value.type == ValueType::Nil) g_sharedValues.erase(key);
        else g_sharedValues[key] = std::move(value);
    }
    lua_pushboolean(state, 1);
    return 1;
}

int LuaSharedGet(lua_State* state)
{
    const char* key = luaL_checkstring(state, 1);
    bool hasDefault = lua_gettop(state) >= 2;
    Value value;
    bool found = false;
    {
        std::lock_guard<std::mutex> lock(g_sharedMutex);
        auto it = g_sharedValues.find(key ? key : "");
        if (it != g_sharedValues.end()) {
            value = it->second;
            found = true;
        }
    }
    if (!found || value.type == ValueType::Nil) {
        if (hasDefault) { lua_pushvalue(state, 2); return 1; }
        lua_pushnil(state);
        return 1;
    }
    switch (value.type) {
    case ValueType::Boolean: lua_pushboolean(state, value.boolean ? 1 : 0); break;
    case ValueType::Number: lua_pushnumber(state, value.number); break;
    case ValueType::String: lua_pushlstring(state, value.string.data(), value.string.size()); break;
    default: lua_pushnil(state); break;
    }
    return 1;
}

int LuaSharedRemove(lua_State* state)
{
    const char* key = luaL_checkstring(state, 1);
    bool removed = false;
    {
        std::lock_guard<std::mutex> lock(g_sharedMutex);
        removed = g_sharedValues.erase(key ? key : "") > 0;
    }
    lua_pushboolean(state, removed ? 1 : 0);
    return 1;
}

int LuaSharedClear(lua_State* state)
{
    (void)state;
    {
        std::lock_guard<std::mutex> lock(g_sharedMutex);
        g_sharedValues.clear();
    }
    lua_pushboolean(state, 1);
    return 1;
}

int LuaSharedKeys(lua_State* state)
{
    std::vector<std::string> keys;
    {
        std::lock_guard<std::mutex> lock(g_sharedMutex);
        keys.reserve(g_sharedValues.size());
        for (const auto& entry : g_sharedValues) keys.push_back(entry.first);
    }
    lua_newtable(state);
    int index = 1;
    for (const std::string& key : keys) {
        lua_pushlstring(state, key.data(), key.size());
        lua_rawseti(state, -2, index++);
    }
    return 1;
}

void PushFunction(lua_State* state, const char* name, lua_CFunction fn)
{
    lua_pushcfunction(state, fn);
    lua_setfield(state, -2, name);
}

} // namespace

int SharedState::Open(lua_State* state)
{
    lua_newtable(state);
    PushFunction(state, "set", &LuaSharedSet);
    PushFunction(state, "get", &LuaSharedGet);
    PushFunction(state, "remove", &LuaSharedRemove);
    PushFunction(state, "clear", &LuaSharedClear);
    PushFunction(state, "keys", &LuaSharedKeys);
    return 1;
}

} // namespace moonloader
