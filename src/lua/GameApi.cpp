#include "GameApi.hpp"

#include "LuaScript.hpp"
#include "ScriptEngine.hpp"
#include "game/GameMemory.hpp"
#include "scm/ScmBridge.hpp"
#include "common.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace moonloader {

namespace {

ScriptEngine* UpvalueEngine(lua_State* state)
{
    return static_cast<ScriptEngine*>(lua_touserdata(state, lua_upvalueindex(1)));
}

float BitsToFloat(uint32_t bits)
{
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

int32_t BitsToInt(uint32_t bits)
{
    int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool CallGetCoordinates(const char* command, uint32_t handle, float& x, float& y, float& z)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle) };
    std::vector<uint32_t> outputs;
    std::string error;
    if (!ScmBridge::Invoke(command, inputs, outputs, &error, 5000) || outputs.size() < 3)
        return false;
    x = BitsToFloat(outputs[0]);
    y = BitsToFloat(outputs[1]);
    z = BitsToFloat(outputs[2]);
    return true;
}

bool CallSetCoordinates(const char* command, uint32_t handle, float x, float y, float z)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<ScmInput> inputs = {
        ScmInput::MakeInt(handle), ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z)
    };
    std::vector<uint32_t> outputs;
    std::string error;
    return ScmBridge::Invoke(command, inputs, outputs, &error, 5000);
}

bool CallGetInt(const char* command, uint32_t handle, int32_t& value)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle) };
    std::vector<uint32_t> outputs;
    std::string error;
    if (!ScmBridge::Invoke(command, inputs, outputs, &error, 5000) || outputs.empty()) return false;
    value = BitsToInt(outputs[0]);
    return true;
}

bool CallGetFloat(const char* command, uint32_t handle, float& value)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle) };
    std::vector<uint32_t> outputs;
    std::string error;
    if (!ScmBridge::Invoke(command, inputs, outputs, &error, 5000) || outputs.empty()) return false;
    value = BitsToFloat(outputs[0]);
    return true;
}

bool CallSetInt(const char* command, uint32_t handle, int32_t value)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle), ScmInput::MakeInt(value) };
    std::vector<uint32_t> outputs;
    std::string error;
    return ScmBridge::Invoke(command, inputs, outputs, &error, 5000);
}

bool CallSetFloat(const char* command, uint32_t handle, float value)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle), ScmInput::MakeFloat(value) };
    std::vector<uint32_t> outputs;
    std::string error;
    return ScmBridge::Invoke(command, inputs, outputs, &error, 5000);
}

bool CallCondition(const char* command, uint32_t handle, bool& result)
{
    result = false;
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle) };
    std::vector<uint32_t> outputs;
    std::string error;
    return ScmBridge::Invoke(command, inputs, outputs, &error, 5000, &result);
}

bool CallVoid(const char* command, uint32_t handle)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle) };
    std::vector<uint32_t> outputs;
    std::string error;
    return ScmBridge::Invoke(command, inputs, outputs, &error, 5000);
}

bool GetPlayerHandle(ScriptEngine* engine, uint32_t& handle)
{
    if (!engine) return false;
    return engine->Game().GetPlayerHandle(handle);
}

bool GetVehicleOfChar(uint32_t handle, uint32_t& vehicle)
{
    if (!ScmBridge::IsAvailable()) return false;
    bool inCar = false;
    if (!CallCondition("is_char_in_any_car", handle, inCar) || !inCar) return false;
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle) };
    std::vector<uint32_t> outputs;
    std::string error;
    if (!ScmBridge::Invoke("store_car_char_is_in", inputs, outputs, &error, 5000) || outputs.empty())
        return false;
    vehicle = outputs[0];
    return true;
}

void RegisterGlobal(lua_State* state, const char* name, lua_CFunction function, ScriptEngine* engine)
{
    lua_pushlightuserdata(state, engine);
    lua_pushcclosure(state, function, 1);
    lua_setglobal(state, name);
}

void RegisterField(lua_State* state, int tableIndex, const char* name, lua_CFunction function,
                   ScriptEngine* engine)
{
    lua_pushlightuserdata(state, engine);
    lua_pushcclosure(state, function, 1);
    lua_setfield(state, tableIndex, name);
}

int LuaIsPlayerPlaying(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    lua_pushboolean(state, engine && engine->Game().IsPlayerAvailable() ? 1 : 0);
    return 1;
}

int LuaGetPlayerPos(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    if (!engine) { lua_pushnil(state); return 1; }
    uint32_t handle = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (GetPlayerHandle(engine, handle) && CallGetCoordinates("get_char_coordinates", handle, x, y, z)) {
        lua_pushnumber(state, x);
        lua_pushnumber(state, y);
        lua_pushnumber(state, z);
        return 3;
    }
    if (!engine->Game().GetPlayerPosition(x, y, z)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, x);
    lua_pushnumber(state, y);
    lua_pushnumber(state, z);
    return 3;
}

int LuaSetPlayerPos(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    if (!engine) { lua_pushboolean(state, 0); return 1; }
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    uint32_t handle = 0;
    bool ok = false;
    if (GetPlayerHandle(engine, handle)) ok = CallSetCoordinates("set_char_coordinates", handle, x, y, z);
    if (!ok) ok = engine->Game().SetPlayerPosition(x, y, z);
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaGetPlayerPed(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uintptr_t ped = engine ? engine->Game().GetPlayerPed() : 0;
    if (!ped) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, static_cast<lua_Number>(ped));
    return 1;
}

int LuaGetPlayerChar(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    if (!GetPlayerHandle(engine, handle)) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, static_cast<lua_Number>(handle));
    return 1;
}

int LuaGetCharPointer(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    uintptr_t pointer = 0;
    if (!engine || !engine->Game().GetCharPointer(handle, pointer) || !pointer) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(pointer));
    return 1;
}

int LuaGetPlayerHealth(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    int32_t value = 0;
    if (!GetPlayerHandle(engine, handle) || !CallGetInt("get_char_health", handle, value)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, value);
    return 1;
}

int LuaSetPlayerHealth(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int32_t value = static_cast<int32_t>(luaL_checknumber(state, 1));
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) && CallSetInt("set_char_health", handle, value);
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaGetPlayerArmour(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    int32_t value = 0;
    if (!GetPlayerHandle(engine, handle) || !CallGetInt("get_char_armour", handle, value)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, value);
    return 1;
}

int LuaGetPlayerHeading(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    float value = 0.0f;
    if (!GetPlayerHandle(engine, handle) || !CallGetFloat("get_char_heading", handle, value)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, value);
    return 1;
}

int LuaSetPlayerHeading(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    float value = static_cast<float>(luaL_checknumber(state, 1));
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) && CallSetFloat("set_char_heading", handle, value);
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaGetPlayerCar(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    uint32_t car = 0;
    if (!GetPlayerHandle(engine, handle) || !GetVehicleOfChar(handle, car)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(car));
    return 1;
}

#define DEFINE_PLAYER_CONDITION(fnName, command) \
    int fnName(lua_State* state) \
    { \
        ScriptEngine* engine = UpvalueEngine(state); \
        uint32_t handle = 0; \
        bool result = false; \
        if (!GetPlayerHandle(engine, handle) || !CallCondition(command, handle, result)) { \
            lua_pushboolean(state, 0); \
            return 1; \
        } \
        lua_pushboolean(state, result ? 1 : 0); \
        return 1; \
    }

DEFINE_PLAYER_CONDITION(LuaIsPlayerOnFoot, "is_char_on_foot")
DEFINE_PLAYER_CONDITION(LuaIsPlayerInAnyCar, "is_char_in_any_car")
DEFINE_PLAYER_CONDITION(LuaIsPlayerDead, "is_char_dead")
DEFINE_PLAYER_CONDITION(LuaIsPlayerAlive, "is_char_still_alive")

#undef DEFINE_PLAYER_CONDITION

int LuaGetPlayerMoney(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    int32_t money = 0;
    if (!GetPlayerHandle(engine, handle) || !CallGetInt("store_score", handle, money)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, money);
    return 1;
}

int LuaAddPlayerMoney(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int32_t delta = static_cast<int32_t>(luaL_checknumber(state, 1));
    uint32_t handle = 0;
    if (!GetPlayerHandle(engine, handle) || !ScmBridge::IsAvailable()) {
        lua_pushboolean(state, 0);
        return 1;
    }
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle), ScmInput::MakeInt(delta) };
    std::vector<uint32_t> outputs;
    std::string error;
    bool ok = ScmBridge::Invoke("add_score", inputs, outputs, &error, 5000);
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaSetPlayerMoney(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int32_t target = static_cast<int32_t>(luaL_checknumber(state, 1));
    uint32_t handle = 0;
    int32_t current = 0;
    if (!GetPlayerHandle(engine, handle) || !CallGetInt("store_score", handle, current)) {
        lua_pushboolean(state, 0);
        return 1;
    }
    int32_t delta = target - current;
    if (delta == 0) { lua_pushboolean(state, 1); return 1; }
    std::vector<ScmInput> inputs = { ScmInput::MakeInt(handle), ScmInput::MakeInt(delta) };
    std::vector<uint32_t> outputs;
    std::string error;
    bool ok = ScmBridge::Invoke("add_score", inputs, outputs, &error, 5000);
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaGetCharPos(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!CallGetCoordinates("get_char_coordinates", handle, x, y, z)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, x);
    lua_pushnumber(state, y);
    lua_pushnumber(state, z);
    return 3;
}

int LuaSetCharPos(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float x = static_cast<float>(luaL_checknumber(state, 2));
    float y = static_cast<float>(luaL_checknumber(state, 3));
    float z = static_cast<float>(luaL_checknumber(state, 4));
    lua_pushboolean(state, CallSetCoordinates("set_char_coordinates", handle, x, y, z) ? 1 : 0);
    return 1;
}

int LuaGetCharHealth(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = 0;
    if (!CallGetInt("get_char_health", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushinteger(state, value);
    return 1;
}

int LuaSetCharHealth(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = static_cast<int32_t>(luaL_checknumber(state, 2));
    lua_pushboolean(state, CallSetInt("set_char_health", handle, value) ? 1 : 0);
    return 1;
}

int LuaGetCharArmour(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = 0;
    if (!CallGetInt("get_char_armour", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushinteger(state, value);
    return 1;
}

int LuaGetCharHeading(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float value = 0.0f;
    if (!CallGetFloat("get_char_heading", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, value);
    return 1;
}

int LuaSetCharHeading(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float value = static_cast<float>(luaL_checknumber(state, 2));
    lua_pushboolean(state, CallSetFloat("set_char_heading", handle, value) ? 1 : 0);
    return 1;
}

int LuaGetCharCar(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    uint32_t car = 0;
    if (!GetVehicleOfChar(handle, car)) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, static_cast<lua_Number>(car));
    return 1;
}

#define DEFINE_CHAR_CONDITION(fnName, command) \
    int fnName(lua_State* state) \
    { \
        uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1)); \
        bool result = false; \
        if (!CallCondition(command, handle, result)) { lua_pushboolean(state, 0); return 1; } \
        lua_pushboolean(state, result ? 1 : 0); \
        return 1; \
    }

DEFINE_CHAR_CONDITION(LuaIsCharOnFoot, "is_char_on_foot")
DEFINE_CHAR_CONDITION(LuaIsCharInAnyCar, "is_char_in_any_car")
DEFINE_CHAR_CONDITION(LuaIsCharDead, "is_char_dead")
DEFINE_CHAR_CONDITION(LuaIsCharStillAlive, "is_char_still_alive")

#undef DEFINE_CHAR_CONDITION

int LuaGetCarPos(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (!CallGetCoordinates("get_car_coordinates", handle, x, y, z)) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, x);
    lua_pushnumber(state, y);
    lua_pushnumber(state, z);
    return 3;
}

int LuaSetCarPos(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float x = static_cast<float>(luaL_checknumber(state, 2));
    float y = static_cast<float>(luaL_checknumber(state, 3));
    float z = static_cast<float>(luaL_checknumber(state, 4));
    lua_pushboolean(state, CallSetCoordinates("set_car_coordinates", handle, x, y, z) ? 1 : 0);
    return 1;
}

int LuaGetCarHealth(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = 0;
    if (!CallGetInt("get_car_health", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushinteger(state, value);
    return 1;
}

int LuaSetCarHealth(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = static_cast<int32_t>(luaL_checknumber(state, 2));
    lua_pushboolean(state, CallSetInt("set_car_health", handle, value) ? 1 : 0);
    return 1;
}

int LuaGetCarHeading(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float value = 0.0f;
    if (!CallGetFloat("get_car_heading", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, value);
    return 1;
}

int LuaSetCarHeading(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float value = static_cast<float>(luaL_checknumber(state, 2));
    lua_pushboolean(state, CallSetFloat("set_car_heading", handle, value) ? 1 : 0);
    return 1;
}

int LuaGetCarModel(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = 0;
    if (!CallGetInt("get_car_model", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushinteger(state, value);
    return 1;
}

int LuaGetCarSpeed(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float value = 0.0f;
    if (!CallGetFloat("get_car_speed", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, value);
    return 1;
}

int LuaDeleteCar(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    lua_pushboolean(state, CallVoid("delete_car", handle) ? 1 : 0);
    return 1;
}

int LuaMarkCarAsNoLongerNeeded(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    lua_pushboolean(state, CallVoid("mark_car_as_no_longer_needed", handle) ? 1 : 0);
    return 1;
}

int LuaGetGameTimer(lua_State* state)
{
    if (!ScmBridge::IsAvailable()) { lua_pushnil(state); return 1; }
    std::vector<ScmInput> inputs;
    std::vector<uint32_t> outputs;
    std::string error;
    if (!ScmBridge::Invoke("get_game_timer", inputs, outputs, &error, 5000) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaGetGroundZ(lua_State* state)
{
    if (!ScmBridge::IsAvailable()) { lua_pushnil(state); return 1; }
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    std::vector<ScmInput> inputs = {
        ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z)
    };
    std::vector<uint32_t> outputs;
    std::string error;
    if (!ScmBridge::Invoke("get_ground_z_for_3d_coord", inputs, outputs, &error, 5000) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, BitsToFloat(outputs[0]));
    return 1;
}

} // namespace

void GameApi::Bind(lua_State* state, LuaScript& script)
{
    ScriptEngine* engine = &script.Engine();

    lua_getglobal(state, "game");
    if (!lua_istable(state, -1)) {
        lua_pop(state, 1);
        lua_newtable(state);
        lua_pushvalue(state, -1);
        lua_setglobal(state, "game");
    }
    int gameTable = lua_gettop(state);

    lua_newtable(state);
    int playerTable = lua_gettop(state);
    lua_newtable(state);
    int charTable = lua_gettop(state);
    lua_newtable(state);
    int carTable = lua_gettop(state);

    auto bind = [&](const char* name, lua_CFunction function, int namespaceTable) {
        RegisterGlobal(state, name, function, engine);
        RegisterField(state, gameTable, name, function, engine);
        if (namespaceTable >= 0) RegisterField(state, namespaceTable, name, function, engine);
    };

    bind("isPlayerPlaying", &LuaIsPlayerPlaying, playerTable);
    bind("getPlayerPos", &LuaGetPlayerPos, playerTable);
    bind("setPlayerPos", &LuaSetPlayerPos, playerTable);
    bind("getPlayerCoordinates", &LuaGetPlayerPos, playerTable);
    bind("setPlayerCoordinates", &LuaSetPlayerPos, playerTable);
    bind("getPlayerPed", &LuaGetPlayerPed, playerTable);
    bind("getPlayerPointer", &LuaGetPlayerPed, playerTable);
    bind("getPlayerChar", &LuaGetPlayerChar, playerTable);
    bind("getPlayerHandle", &LuaGetPlayerChar, playerTable);
    bind("getPlayerHealth", &LuaGetPlayerHealth, playerTable);
    bind("setPlayerHealth", &LuaSetPlayerHealth, playerTable);
    bind("getPlayerArmour", &LuaGetPlayerArmour, playerTable);
    bind("getPlayerArmor", &LuaGetPlayerArmour, playerTable);
    bind("getPlayerHeading", &LuaGetPlayerHeading, playerTable);
    bind("setPlayerHeading", &LuaSetPlayerHeading, playerTable);
    bind("getPlayerCar", &LuaGetPlayerCar, playerTable);
    bind("isPlayerOnFoot", &LuaIsPlayerOnFoot, playerTable);
    bind("isPlayerInAnyCar", &LuaIsPlayerInAnyCar, playerTable);
    bind("isPlayerDead", &LuaIsPlayerDead, playerTable);
    bind("isPlayerAlive", &LuaIsPlayerAlive, playerTable);
    bind("getPlayerMoney", &LuaGetPlayerMoney, playerTable);
    bind("addPlayerMoney", &LuaAddPlayerMoney, playerTable);
    bind("setPlayerMoney", &LuaSetPlayerMoney, playerTable);

    bind("getCharPointer", &LuaGetCharPointer, charTable);
    bind("getCharPos", &LuaGetCharPos, charTable);
    bind("getCharCoordinates", &LuaGetCharPos, charTable);
    bind("setCharPos", &LuaSetCharPos, charTable);
    bind("setCharCoordinates", &LuaSetCharPos, charTable);
    bind("getCharHealth", &LuaGetCharHealth, charTable);
    bind("setCharHealth", &LuaSetCharHealth, charTable);
    bind("getCharArmour", &LuaGetCharArmour, charTable);
    bind("getCharArmor", &LuaGetCharArmour, charTable);
    bind("getCharHeading", &LuaGetCharHeading, charTable);
    bind("setCharHeading", &LuaSetCharHeading, charTable);
    bind("getCharCar", &LuaGetCharCar, charTable);
    bind("isCharOnFoot", &LuaIsCharOnFoot, charTable);
    bind("isCharInAnyCar", &LuaIsCharInAnyCar, charTable);
    bind("isCharDead", &LuaIsCharDead, charTable);
    bind("isCharStillAlive", &LuaIsCharStillAlive, charTable);

    bind("getCarPos", &LuaGetCarPos, carTable);
    bind("getCarCoordinates", &LuaGetCarPos, carTable);
    bind("setCarPos", &LuaSetCarPos, carTable);
    bind("setCarCoordinates", &LuaSetCarPos, carTable);
    bind("getCarHealth", &LuaGetCarHealth, carTable);
    bind("setCarHealth", &LuaSetCarHealth, carTable);
    bind("getCarHeading", &LuaGetCarHeading, carTable);
    bind("setCarHeading", &LuaSetCarHeading, carTable);
    bind("getCarModel", &LuaGetCarModel, carTable);
    bind("getCarSpeed", &LuaGetCarSpeed, carTable);
    bind("deleteCar", &LuaDeleteCar, carTable);
    bind("markCarAsNoLongerNeeded", &LuaMarkCarAsNoLongerNeeded, carTable);

    bind("getGameTimer", &LuaGetGameTimer, -1);
    bind("getGroundZ", &LuaGetGroundZ, -1);

    lua_pushvalue(state, playerTable);
    lua_setglobal(state, "player");
    lua_pushvalue(state, charTable);
    lua_setglobal(state, "char");
    lua_pushvalue(state, carTable);
    lua_setglobal(state, "car");

    lua_newtable(state);
    int offsetsTable = lua_gettop(state);
    auto off = [&](const char* name, double value) {
        lua_pushnumber(state, value);
        lua_setfield(state, offsetsTable, name);
    };
    off("positionX", static_cast<double>(common::PlayerMemoryOffsets::PositionX));
    off("positionY", static_cast<double>(common::PlayerMemoryOffsets::PositionY));
    off("positionZ", static_cast<double>(common::PlayerMemoryOffsets::PositionZ));
    off("pedInVehicleFlag", static_cast<double>(common::PlayerMemoryOffsets::PedInVehicleFlag));
    off("pedVehiclePointer", static_cast<double>(common::PlayerMemoryOffsets::PedVehiclePointer));
    off("poolEntityStride", static_cast<double>(common::PlayerMemoryOffsets::PoolEntityStride));
    lua_setfield(state, gameTable, "offsets");

    lua_pushvalue(state, playerTable);
    lua_setfield(state, gameTable, "player");
    lua_pushvalue(state, charTable);
    lua_setfield(state, gameTable, "char");
    lua_pushvalue(state, carTable);
    lua_setfield(state, gameTable, "car");

    lua_settop(state, gameTable - 1);
}

} // namespace moonloader
