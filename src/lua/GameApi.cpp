#include "GameApi.hpp"

#include "LuaScript.hpp"
#include "ScriptEngine.hpp"
#include "game/GameMemory.hpp"
#include "core/FileSystem.hpp"
#include "scm/ScmBridge.hpp"
#include "core/PerfStats.hpp"
#include "common.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdint>
#include <utility>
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
    return vehicle != 0 && vehicle != 0xFFFFFFFFu;
}

bool InvokeCommand(const char* command, const std::vector<ScmInput>& inputs)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<uint32_t> outputs;
    std::string error;
    return ScmBridge::Invoke(command, inputs, outputs, &error, 5000);
}

int LuaSetPlayerFrozen(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    bool frozen = lua_toboolean(state, 1) != 0;
    uint32_t handle = 0;
    if (!GetPlayerHandle(engine, handle)) {
        lua_pushboolean(state, 0);
        return 1;
    }
    bool ok = InvokeCommand("freeze_char_position", { ScmInput::MakeInt(handle), ScmInput::MakeInt(frozen ? 1 : 0) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaSetPlayerFastReload(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    bool enabled = lua_toboolean(state, 1) != 0;
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeCommand("set_player_fast_reload", { ScmInput::MakeInt(handle), ScmInput::MakeInt(enabled ? 1 : 0) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaSetPlayerInfiniteSprint(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    bool enabled = lua_toboolean(state, 1) != 0;
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeCommand("set_player_never_gets_tired", { ScmInput::MakeInt(handle), ScmInput::MakeInt(enabled ? 1 : 0) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaSetPlayerControlEnabled(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    bool enabled = lua_toboolean(state, 1) != 0;
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeCommand("set_player_control", { ScmInput::MakeInt(handle), ScmInput::MakeInt(enabled ? 1 : 0) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaHudSetVisible(lua_State* state)
{
    bool visible = lua_toboolean(state, 1) != 0;
    bool ok = InvokeCommand("display_hud", { ScmInput::MakeInt(visible ? 1 : 0) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaHudSetRadarVisible(lua_State* state)
{
    bool visible = lua_toboolean(state, 1) != 0;
    bool ok = InvokeCommand("display_radar", { ScmInput::MakeInt(visible ? 1 : 0) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

bool InvokeOutputs(const char* command, const std::vector<ScmInput>& inputs,
                   std::vector<uint32_t>& outputs, bool* conditionResult = nullptr)
{
    if (!ScmBridge::IsAvailable()) return false;
    std::string error;
    outputs.clear();
    return ScmBridge::Invoke(command, inputs, outputs, &error, 5000, conditionResult);
}

bool InvokeBool(const char* command, const std::vector<ScmInput>& inputs)
{
    std::vector<uint32_t> outputs;
    return InvokeOutputs(command, inputs, outputs);
}

int LuaRequestModel(lua_State* state)
{
    int model = static_cast<int>(luaL_checkinteger(state, 1));
    bool ok = InvokeBool("request_model", { ScmInput::MakeInt(model) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaCharExists(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool result = false;
    std::vector<uint32_t> outputs;
    bool ok = InvokeOutputs("does_char_exist", { ScmInput::MakeInt(handle) }, outputs, &result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaCarExists(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool result = false;
    std::vector<uint32_t> outputs;
    bool ok = InvokeOutputs("does_vehicle_exist", { ScmInput::MakeInt(handle) }, outputs, &result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaCharDelete(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    if (engine) engine->Events().UntrackPed(handle);
    bool ok = InvokeBool("delete_char", { ScmInput::MakeInt(handle) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaCarDelete(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    if (engine) engine->Events().UntrackVehicle(handle);
    bool ok = InvokeBool("delete_car", { ScmInput::MakeInt(handle) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaCharSetAccuracy(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int value = static_cast<int>(luaL_checkinteger(state, 2));
    bool ok = InvokeBool("set_char_accuracy", { ScmInput::MakeInt(handle), ScmInput::MakeInt(value) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaCharKillOnFoot(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    uint32_t target = static_cast<uint32_t>(luaL_checknumber(state, 2));
    bool ok = InvokeBool("set_char_obj_kill_char_on_foot", { ScmInput::MakeInt(handle), ScmInput::MakeInt(target) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaCharForcedThreat(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    uint32_t target = static_cast<uint32_t>(luaL_checknumber(state, 2));
    bool ok = InvokeBool("set_char_forced_threat_to_char", { ScmInput::MakeInt(handle), ScmInput::MakeInt(target) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaCharAddArmour(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int value = static_cast<int>(luaL_checkinteger(state, 2));
    bool ok = InvokeBool("add_armour_to_char", { ScmInput::MakeInt(handle), ScmInput::MakeInt(value) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaPlayerAddArmour(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int value = static_cast<int>(luaL_checkinteger(state, 1));
    uint32_t handle = 0;
    if (!GetPlayerHandle(engine, handle)) { lua_pushboolean(state, 0); return 1; }
    bool ok = InvokeBool("add_armour_to_char", { ScmInput::MakeInt(handle), ScmInput::MakeInt(value) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaAddBlipForCar(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("add_blip_for_car", { ScmInput::MakeInt(handle) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(outputs[0]));
    return 1;
}

int LuaRemoveBlip(lua_State* state)
{
    uint32_t blip = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool ok = InvokeBool("remove_blip", { ScmInput::MakeInt(blip) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaClearAllBlips(lua_State* state)
{
    (void)state;
    bool ok = InvokeBool("clear_all_radar_blips", {});
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaClearArea(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    float radius = static_cast<float>(luaL_checknumber(state, 4));
    int flags = static_cast<int>(luaL_optinteger(state, 5, 0));
    bool ok = InvokeBool("clear_area", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y),
        ScmInput::MakeFloat(z), ScmInput::MakeFloat(radius), ScmInput::MakeInt(flags) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaSetTimeOfDay(lua_State* state)
{
    int hour = static_cast<int>(luaL_checkinteger(state, 1));
    int minute = static_cast<int>(luaL_checkinteger(state, 2));
    bool ok = InvokeBool("set_time_of_day", { ScmInput::MakeInt(hour), ScmInput::MakeInt(minute) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaForceWeather(lua_State* state)
{
    int weather = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InvokeBool("force_weather", { ScmInput::MakeInt(weather) }) ? 1 : 0);
    return 1;
}

int LuaReleaseWeather(lua_State* state)
{
    lua_pushboolean(state, InvokeBool("release_weather", {}) ? 1 : 0);
    return 1;
}

int LuaForceWeatherNow(lua_State* state)
{
    int weather = static_cast<int>(luaL_checkinteger(state, 1));
    bool ok = InvokeBool("force_weather_now", { ScmInput::MakeInt(weather) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaAddExplosion(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    int type = static_cast<int>(luaL_checkinteger(state, 4));
    bool ok = InvokeBool("add_explosion", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y),
        ScmInput::MakeFloat(z), ScmInput::MakeInt(type) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

bool PushHandleOrNil(lua_State* state, const std::vector<uint32_t>& outputs)
{
    if (outputs.empty() || outputs[0] == 0xFFFFFFFFu) { lua_pushnil(state); return false; }
    lua_pushnumber(state, static_cast<lua_Number>(outputs[0]));
    return true;
}

bool EnsureModelLoaded(int model, uint32_t timeoutMs);

int LuaObjectCreateCommon(lua_State* state, const char* command)
{
    int model = static_cast<int>(luaL_checkinteger(state, 1));
    float x = static_cast<float>(luaL_checknumber(state, 2));
    float y = static_cast<float>(luaL_checknumber(state, 3));
    float z = static_cast<float>(luaL_checknumber(state, 4));
    uint32_t timeout = static_cast<uint32_t>(luaL_optinteger(state, 5, 3000));
    if (!EnsureModelLoaded(model, timeout)) {
        lua_pushnil(state);
        lua_pushfstring(state, "model %d was not loaded", model);
        return 2;
    }
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs(command, { ScmInput::MakeInt(model), ScmInput::MakeFloat(x),
        ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }, outputs)) {
        lua_pushnil(state);
        lua_pushliteral(state, "create_object failed");
        return 2;
    }
    if (!PushHandleOrNil(state, outputs)) {
        lua_pushliteral(state, "create_object failed");
        return 2;
    }
    ScriptEngine* engine = UpvalueEngine(state);
    if (engine) engine->Events().TrackObject(static_cast<uint32_t>(outputs[0]));
    return 1;
}

bool InvokeConditionInt(const char* command, int value, bool& result);

int LuaMissionCanPlayerStart(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool result = false;
    bool ok = CallCondition("can_player_start_mission", handle, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaMissionIsMissionScript(lua_State* state)
{
    bool result = false;
    if (!ScmBridge::IsAvailable()) { lua_pushboolean(state, 0); return 1; }
    std::vector<uint32_t> outputs;
    std::string error;
    bool ok = ScmBridge::Invoke("is_this_script_a_mission", {}, outputs, &error, 5000, &result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaMissionRegisterGiven(lua_State* state)
{
    (void)state;
    lua_pushboolean(state, InvokeBool("register_mission_given", {}) ? 1 : 0);
    return 1;
}

int LuaMissionRegisterPassed(lua_State* state)
{
    const char* key = luaL_checkstring(state, 1);
    lua_pushboolean(state, InvokeBool("register_mission_passed", { ScmInput::MakeString(key) }) ? 1 : 0);
    return 1;
}

int LuaMissionRegisterOddjobPassed(lua_State* state)
{
    (void)state;
    lua_pushboolean(state, InvokeBool("register_oddjob_mission_passed", {}) ? 1 : 0);
    return 1;
}

int LuaMissionSetTotal(lua_State* state)
{
    int count = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InvokeBool("set_total_number_of_missions", { ScmInput::MakeInt(count) }) ? 1 : 0);
    return 1;
}

int LuaMissionPlayPassedTune(lua_State* state)
{
    int id = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InvokeBool("play_mission_passed_tune", { ScmInput::MakeInt(id) }) ? 1 : 0);
    return 1;
}

int LuaMissionLoadText(lua_State* state)
{
    const char* name = luaL_checkstring(state, 1);
    lua_pushboolean(state, InvokeBool("load_mission_text", { ScmInput::MakeString(name) }) ? 1 : 0);
    return 1;
}

int LuaMissionRestartCritical(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    float heading = static_cast<float>(luaL_optnumber(state, 4, 0.0));
    lua_pushboolean(state, InvokeBool("restart_critical_mission",
        { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z), ScmInput::MakeFloat(heading) }) ? 1 : 0);
    return 1;
}

int LuaAudioPlayContinuous(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    int soundId = static_cast<int>(luaL_checkinteger(state, 4));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("add_continuous_sound", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y),
        ScmInput::MakeFloat(z), ScmInput::MakeInt(soundId) }, outputs)) {
        lua_pushnil(state);
        return 1;
    }
    PushHandleOrNil(state, outputs);
    return 1;
}

int LuaAudioStop(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    lua_pushboolean(state, CallVoid("remove_sound", handle) ? 1 : 0);
    return 1;
}

int LuaAudioGetRadioChannel(lua_State* state)
{
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_radio_channel", {}, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaAudioSetRadioChannel(lua_State* state)
{
    int channel = static_cast<int>(luaL_checkinteger(state, 1));
    int startMs = static_cast<int>(luaL_optinteger(state, 2, 0));
    lua_pushboolean(state, InvokeBool("set_radio_channel", { ScmInput::MakeInt(channel), ScmInput::MakeInt(startMs) }) ? 1 : 0);
    return 1;
}

int LuaAudioPlayPoliceRadio(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    lua_pushboolean(state, InvokeBool("police_radio_message", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }) ? 1 : 0);
    return 1;
}

int LuaAudioHasMissionAudioLoaded(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    bool result = false;
    bool ok = InvokeConditionInt("has_mission_audio_loaded", slot, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaAudioHasMissionAudioFinished(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    bool result = false;
    bool ok = InvokeConditionInt("has_mission_audio_finished", slot, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaAudioGetFreeMissionAudioSlot(lua_State* state)
{
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_free_mission_audio_slot", {}, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaAudioGetMissionAudioBusyCount(lua_State* state)
{
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_mission_audio_slot_busy_count", {}, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaAudioLoadMissionAudio(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    const char* name = luaL_checkstring(state, 2);
    lua_pushboolean(state, InvokeBool("load_mission_audio", { ScmInput::MakeInt(slot), ScmInput::MakeString(name) }) ? 1 : 0);
    return 1;
}

int LuaAudioPlayMissionAudio(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    bool enable = lua_toboolean(state, 2) != 0;
    lua_pushboolean(state, InvokeBool("play_mission_audio", { ScmInput::MakeInt(slot), ScmInput::MakeInt(enable ? 1 : 0) }) ? 1 : 0);
    return 1;
}

int LuaAudioSetMissionAudioPosition(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    float x = static_cast<float>(luaL_checknumber(state, 2));
    float y = static_cast<float>(luaL_checknumber(state, 3));
    float z = static_cast<float>(luaL_checknumber(state, 4));
    lua_pushboolean(state, InvokeBool("set_mission_audio_position",
        { ScmInput::MakeInt(slot), ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }) ? 1 : 0);
    return 1;
}

int LuaAudioClearMissionAudio(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InvokeBool("clear_mission_audio", { ScmInput::MakeInt(slot) }) ? 1 : 0);
    return 1;
}

int LuaAudioGetMissionAudioDuration(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_mission_audio_duration", { ScmInput::MakeInt(slot) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaInteriorGetRadius(lua_State* state)
{
    int interior = static_cast<int>(luaL_checkinteger(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_interior_radius", { ScmInput::MakeInt(interior) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaInteriorGetPosition(lua_State* state)
{
    int interior = static_cast<int>(luaL_checkinteger(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_interior_position", { ScmInput::MakeInt(interior) }, outputs) || outputs.size() < 3) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    lua_pushinteger(state, BitsToInt(outputs[1]));
    lua_pushinteger(state, BitsToInt(outputs[2]));
    return 3;
}

bool InvokeConditionInt(const char* command, int value, bool& result);

bool EnsureModelLoaded(int model, uint32_t timeoutMs)
{
    if (model <= 0 || !ScmBridge::IsAvailable()) return false;
    bool loaded = false;
    if (InvokeConditionInt("has_model_loaded", model, loaded) && loaded) return true;
    if (!InvokeBool("request_model", { ScmInput::MakeInt(model) })) return false;
    const ULONGLONG start = GetTickCount64();
    while (GetTickCount64() - start <= timeoutMs) {
        if (InvokeConditionInt("has_model_loaded", model, loaded) && loaded) return true;
        Sleep(10);
    }
    return false;
}

int LuaGameLoadModel(lua_State* state)
{
    int model = static_cast<int>(luaL_checkinteger(state, 1));
    uint32_t timeout = static_cast<uint32_t>(luaL_optinteger(state, 2, 3000));
    lua_pushboolean(state, EnsureModelLoaded(model, timeout) ? 1 : 0);
    return 1;
}

int LuaCarCreate(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int model = static_cast<int>(luaL_checkinteger(state, 1));
    float x = static_cast<float>(luaL_checknumber(state, 2));
    float y = static_cast<float>(luaL_checknumber(state, 3));
    float z = static_cast<float>(luaL_checknumber(state, 4));
    float heading = static_cast<float>(luaL_optnumber(state, 5, 0.0));
    uint32_t timeout = static_cast<uint32_t>(luaL_optinteger(state, 6, 3000));
    if (!EnsureModelLoaded(model, timeout)) {
        lua_pushnil(state);
        lua_pushfstring(state, "model %d was not loaded", model);
        return 2;
    }
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("create_car", { ScmInput::MakeInt(model), ScmInput::MakeFloat(x),
        ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }, outputs) || outputs.empty() ||
        outputs[0] == 0 || outputs[0] == 0xFFFFFFFFu) {
        lua_pushnil(state);
        lua_pushliteral(state, "create_car failed");
        return 2;
    }
    uint32_t handle = outputs[0];
    if (engine) engine->Events().TrackVehicle(handle);
    if (heading != 0.0f) {
        InvokeBool("set_car_heading", { ScmInput::MakeInt(handle), ScmInput::MakeFloat(heading) });
    }
    lua_pushnumber(state, static_cast<lua_Number>(handle));
    return 1;
}

int LuaCharCreate(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int model = static_cast<int>(luaL_checkinteger(state, 1));
    float x = static_cast<float>(luaL_checknumber(state, 2));
    float y = static_cast<float>(luaL_checknumber(state, 3));
    float z = static_cast<float>(luaL_checknumber(state, 4));
    int pedType = static_cast<int>(luaL_optinteger(state, 5, 4));
    float heading = static_cast<float>(luaL_optnumber(state, 6, 0.0));
    uint32_t timeout = static_cast<uint32_t>(luaL_optinteger(state, 7, 3000));
    if (!EnsureModelLoaded(model, timeout)) {
        lua_pushnil(state);
        lua_pushfstring(state, "model %d was not loaded", model);
        return 2;
    }
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("create_char", { ScmInput::MakeInt(pedType), ScmInput::MakeInt(model),
        ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }, outputs) ||
        outputs.empty() || outputs[0] == 0 || outputs[0] == 0xFFFFFFFFu) {
        lua_pushnil(state);
        lua_pushliteral(state, "create_char failed");
        return 2;
    }
    uint32_t handle = outputs[0];
    if (engine) engine->Events().TrackPed(handle);
    if (heading != 0.0f) {
        InvokeBool("set_char_heading", { ScmInput::MakeInt(handle), ScmInput::MakeFloat(heading) });
    }
    lua_pushnumber(state, static_cast<lua_Number>(handle));
    return 1;
}

int LuaObjectCreate(lua_State* state) { return LuaObjectCreateCommon(state, "create_object"); }
int LuaObjectCreateNoOffset(lua_State* state) { return LuaObjectCreateCommon(state, "create_object_no_offset"); }

int LuaObjectExists(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool result = false;
    bool ok = CallCondition("does_object_exist", handle, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaObjectDelete(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    if (engine) engine->Events().UntrackObject(handle);
    lua_pushboolean(state, CallVoid("delete_object", handle) ? 1 : 0);
    return 1;
}

int LuaObjectGetPos(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float x = 0, y = 0, z = 0;
    if (!CallGetCoordinates("get_object_coordinates", handle, x, y, z)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, x);
    lua_pushnumber(state, y);
    lua_pushnumber(state, z);
    return 3;
}

int LuaObjectSetPos(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float x = static_cast<float>(luaL_checknumber(state, 2));
    float y = static_cast<float>(luaL_checknumber(state, 3));
    float z = static_cast<float>(luaL_checknumber(state, 4));
    lua_pushboolean(state, CallSetCoordinates("set_object_coordinates", handle, x, y, z) ? 1 : 0);
    return 1;
}

int LuaObjectGetHeading(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float value = 0;
    if (!CallGetFloat("get_object_heading", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, value);
    return 1;
}

int LuaObjectSetHeading(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float value = static_cast<float>(luaL_checknumber(state, 2));
    lua_pushboolean(state, CallSetFloat("set_object_heading", handle, value) ? 1 : 0);
    return 1;
}

int LuaObjectSetVelocity(lua_State* state, const char* command)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    float vx = static_cast<float>(luaL_checknumber(state, 2));
    float vy = static_cast<float>(luaL_checknumber(state, 3));
    float vz = static_cast<float>(luaL_checknumber(state, 4));
    bool ok = InvokeBool(command, { ScmInput::MakeInt(handle), ScmInput::MakeFloat(vx),
        ScmInput::MakeFloat(vy), ScmInput::MakeFloat(vz) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaObjectSetVelocity(lua_State* state) { return LuaObjectSetVelocity(state, "set_object_velocity"); }
int LuaObjectAddVelocity(lua_State* state) { return LuaObjectSetVelocity(state, "add_to_object_velocity"); }

int LuaObjectSetBool(lua_State* state, const char* command)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool enabled = lua_toboolean(state, 2) != 0;
    bool ok = InvokeBool(command, { ScmInput::MakeInt(handle), ScmInput::MakeInt(enabled ? 1 : 0) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaObjectSetCollision(lua_State* state) { return LuaObjectSetBool(state, "set_object_collision"); }
int LuaObjectSetDynamic(lua_State* state) { return LuaObjectSetBool(state, "set_object_dynamic"); }
int LuaObjectSetDrawLast(lua_State* state) { return LuaObjectSetBool(state, "set_object_draw_last"); }

int LuaObjectMarkNoLongerNeeded(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    lua_pushboolean(state, CallVoid("mark_object_as_no_longer_needed", handle) ? 1 : 0);
    return 1;
}

int LuaObjectDontRemove(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    lua_pushboolean(state, CallVoid("dont_remove_object", handle) ? 1 : 0);
    return 1;
}

int LuaObjectIsOnScreen(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool result = false;
    bool ok = CallCondition("is_object_on_screen", handle, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaObjectIsInWater(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool result = false;
    bool ok = CallCondition("is_object_in_water", handle, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaObjectIsAlive(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool result = false;
    bool ok = CallCondition("is_object_still_alive", handle, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaObjectGetHealth(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = 0;
    if (!CallGetInt("get_object_health", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushinteger(state, value);
    return 1;
}

int LuaObjectSetHealth(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = static_cast<int32_t>(luaL_checknumber(state, 2));
    lua_pushboolean(state, CallSetInt("set_object_health_to", handle, value) ? 1 : 0);
    return 1;
}

int LuaPickupCreate(lua_State* state)
{
    int model = static_cast<int>(luaL_checkinteger(state, 1));
    int type = static_cast<int>(luaL_checkinteger(state, 2));
    float x = static_cast<float>(luaL_checknumber(state, 3));
    float y = static_cast<float>(luaL_checknumber(state, 4));
    float z = static_cast<float>(luaL_checknumber(state, 5));
    uint32_t timeout = static_cast<uint32_t>(luaL_optinteger(state, 6, 3000));
    if (!EnsureModelLoaded(model, timeout)) {
        lua_pushnil(state);
        lua_pushfstring(state, "model %d was not loaded", model);
        return 2;
    }
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("create_pickup", { ScmInput::MakeInt(model), ScmInput::MakeInt(type),
        ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }, outputs)) {
        lua_pushnil(state);
        lua_pushliteral(state, "create_pickup failed");
        return 2;
    }
    if (!PushHandleOrNil(state, outputs)) {
        lua_pushliteral(state, "create_pickup failed");
        return 2;
    }
    return 1;
}

int LuaPickupCreateMoney(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    int cash = static_cast<int>(luaL_checkinteger(state, 4));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("create_money_pickup", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y),
        ScmInput::MakeFloat(z), ScmInput::MakeInt(cash) }, outputs)) {
        lua_pushnil(state);
        return 1;
    }
    PushHandleOrNil(state, outputs);
    return 1;
}

int LuaPickupCreateWithAmmo(lua_State* state)
{
    int model = static_cast<int>(luaL_checkinteger(state, 1));
    int type = static_cast<int>(luaL_checkinteger(state, 2));
    int ammo = static_cast<int>(luaL_checkinteger(state, 3));
    float x = static_cast<float>(luaL_checknumber(state, 4));
    float y = static_cast<float>(luaL_checknumber(state, 5));
    float z = static_cast<float>(luaL_checknumber(state, 6));
    uint32_t timeout = static_cast<uint32_t>(luaL_optinteger(state, 7, 3000));
    if (!EnsureModelLoaded(model, timeout)) {
        lua_pushnil(state);
        lua_pushfstring(state, "model %d was not loaded", model);
        return 2;
    }
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("create_pickup_with_ammo", { ScmInput::MakeInt(model), ScmInput::MakeInt(type),
        ScmInput::MakeInt(ammo), ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }, outputs)) {
        lua_pushnil(state);
        lua_pushliteral(state, "create_pickup_with_ammo failed");
        return 2;
    }
    if (!PushHandleOrNil(state, outputs)) {
        lua_pushliteral(state, "create_pickup_with_ammo failed");
        return 2;
    }
    return 1;
}

int LuaPickupHasBeenCollected(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool result = false;
    bool ok = CallCondition("has_pickup_been_collected", handle, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaPickupRemove(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    lua_pushboolean(state, CallVoid("remove_pickup", handle) ? 1 : 0);
    return 1;
}

int LuaPickupAddBlip(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("add_blip_for_pickup", { ScmInput::MakeInt(handle) }, outputs)) {
        lua_pushnil(state);
        return 1;
    }
    PushHandleOrNil(state, outputs);
    return 1;
}

namespace {

bool ResolveSaveDirectory(std::string& out)
{
    char docs[MAX_PATH] = {};
    if (SHGetFolderPathA(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, docs) != S_OK) return false;
    out = docs;
    if (!out.empty() && out.back() != '\\' && out.back() != '/') out += '\\';
    out += "GTA Vice City Stories User Files\\";
    return true;
}

std::string SaveSlotPath(const std::string& directory, int slot)
{
    return directory + "GTAVCSsf" + std::to_string(slot + 1) + ".b";
}

bool QuerySaveSlot(const std::string& directory, int slot, WIN32_FILE_ATTRIBUTE_DATA& data)
{
    std::string path = SaveSlotPath(directory, slot);
    return GetFileAttributesExA(path.c_str(), GetFileExInfoStandard, &data) != 0 &&
           (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool IsSaveFileValid(const WIN32_FILE_ATTRIBUTE_DATA& data)
{
    if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) return false;
    ULARGE_INTEGER size;
    size.LowPart = data.nFileSizeLow;
    size.HighPart = data.nFileSizeHigh;
    return size.QuadPart > 0;
}

uint64_t FileTimeToUnix(const FILETIME& ft)
{
    ULARGE_INTEGER value;
    value.LowPart = ft.dwLowDateTime;
    value.HighPart = ft.dwHighDateTime;
    if (value.QuadPart < 116444736000000000ULL) return 0;
    return (value.QuadPart - 116444736000000000ULL) / 10000000ULL;
}

}

namespace {

void PushHandleArray(lua_State* state, const std::vector<uint32_t>& handles)
{
    lua_newtable(state);
    for (size_t i = 0; i < handles.size(); ++i) {
        lua_pushnumber(state, static_cast<lua_Number>(handles[i]));
        lua_rawseti(state, -2, static_cast<lua_Integer>(i + 1));
    }
}

}

int LuaGameGetPeds(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    size_t limit = static_cast<size_t>(luaL_optinteger(state, 1, 256));
    if (limit == 0) limit = 256;
    if (limit > 1024) limit = 1024;
    std::vector<uint32_t> handles;
    if (engine) engine->Game().GetPeds(handles, limit);
    PushHandleArray(state, handles);
    return 1;
}

int LuaGameGetNearbyPeds(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    float radius = static_cast<float>(luaL_checknumber(state, 4));
    size_t limit = static_cast<size_t>(luaL_optinteger(state, 5, 64));
    if (limit == 0) limit = 64;
    if (limit > 512) limit = 512;
    std::vector<uint32_t> handles;
    if (engine) engine->Game().GetNearbyPeds(x, y, z, radius, handles, limit);
    PushHandleArray(state, handles);
    return 1;
}

int LuaGameGetTrackedPeds(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    PushHandleArray(state, engine ? engine->Events().TrackedPeds() : std::vector<uint32_t>{});
    return 1;
}

int LuaGameGetTrackedVehicles(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    PushHandleArray(state, engine ? engine->Events().TrackedVehicles() : std::vector<uint32_t>{});
    return 1;
}

int LuaGameGetTrackedObjects(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    PushHandleArray(state, engine ? engine->Events().TrackedObjects() : std::vector<uint32_t>{});
    return 1;
}

int LuaGameGetVehicles(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    size_t limit = static_cast<size_t>(luaL_optinteger(state, 1, 256));
    if (limit == 0) limit = 256;
    if (limit > 1024) limit = 1024;
    std::vector<uint32_t> handles;
    if (engine) engine->Game().GetVehicles(handles, limit);
    PushHandleArray(state, handles);
    return 1;
}

int LuaGameGetNearbyVehicles(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    float radius = static_cast<float>(luaL_checknumber(state, 4));
    size_t limit = static_cast<size_t>(luaL_optinteger(state, 5, 32));
    if (limit == 0) limit = 32;
    if (limit > 256) limit = 256;
    std::vector<uint32_t> handles;
    if (engine) engine->Game().GetNearbyVehicles(x, y, z, radius, handles, limit);
    PushHandleArray(state, handles);
    return 1;
}

int LuaGameGetObjects(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    size_t limit = static_cast<size_t>(luaL_optinteger(state, 1, 1024));
    if (limit == 0) limit = 1024;
    if (limit > 4096) limit = 4096;
    std::vector<uint32_t> handles;
    if (engine) engine->Game().GetObjects(handles, limit);
    PushHandleArray(state, handles);
    return 1;
}

int LuaGameGetNearbyObjects(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    float radius = static_cast<float>(luaL_checknumber(state, 4));
    size_t limit = static_cast<size_t>(luaL_optinteger(state, 5, 32));
    if (limit == 0) limit = 32;
    if (limit > 256) limit = 256;
    std::vector<uint32_t> handles;
    if (engine) engine->Game().GetNearbyObjects(x, y, z, radius, handles, limit);
    PushHandleArray(state, handles);
    return 1;
}

int LuaTrackPed(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    if (engine) engine->Events().TrackPed(handle);
    lua_pushboolean(state, engine != nullptr);
    return 1;
}

int LuaUntrackPed(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    if (engine) engine->Events().UntrackPed(handle);
    lua_pushboolean(state, engine != nullptr);
    return 1;
}

int LuaTrackVehicle(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    if (engine) engine->Events().TrackVehicle(handle);
    lua_pushboolean(state, engine != nullptr);
    return 1;
}

int LuaTrackObject(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    if (engine) engine->Events().TrackObject(handle);
    lua_pushboolean(state, engine != nullptr);
    return 1;
}

int LuaUntrackObject(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    if (engine) engine->Events().UntrackObject(handle);
    lua_pushboolean(state, engine != nullptr);
    return 1;
}

int LuaUntrackVehicle(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    if (engine) engine->Events().UntrackVehicle(handle);
    lua_pushboolean(state, engine != nullptr);
    return 1;
}

int LuaGameSetGlobalEntityEvents(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    bool enabled = lua_toboolean(state, 1) != 0;
    if (engine) engine->Events().SetGlobalEntityEvents(enabled);
    lua_pushboolean(state, engine ? 1 : 0);
    return 1;
}

int LuaGameGetGlobalEntityEvents(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    lua_pushboolean(state, (engine && engine->Events().GlobalEntityEvents()) ? 1 : 0);
    return 1;
}

int LuaIsSaveSlotValid(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    std::string directory;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    bool ok = slot >= 0 && slot <= 7 && ResolveSaveDirectory(directory) &&
        QuerySaveSlot(directory, slot, data) && IsSaveFileValid(data);
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaGetSaveSlotInfo(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    if (slot < 0 || slot > 7) { lua_pushnil(state); return 1; }
    std::string directory;
    if (!ResolveSaveDirectory(directory)) { lua_pushnil(state); return 1; }
    std::string path = SaveSlotPath(directory, slot);
    WIN32_FILE_ATTRIBUTE_DATA data{};
    bool exists = QuerySaveSlot(directory, slot, data);
    ULARGE_INTEGER size{};
    size.LowPart = data.nFileSizeLow;
    size.HighPart = data.nFileSizeHigh;
    lua_newtable(state);
    lua_pushinteger(state, slot); lua_setfield(state, -2, "slot");
    lua_pushstring(state, path.c_str()); lua_setfield(state, -2, "path");
    lua_pushboolean(state, exists ? 1 : 0); lua_setfield(state, -2, "exists");
    lua_pushboolean(state, (exists && IsSaveFileValid(data)) ? 1 : 0); lua_setfield(state, -2, "valid");
    lua_pushnumber(state, static_cast<lua_Number>(exists ? size.QuadPart : 0)); lua_setfield(state, -2, "size");
    lua_pushnumber(state, static_cast<lua_Number>(exists ? FileTimeToUnix(data.ftLastWriteTime) : 0)); lua_setfield(state, -2, "modified");
    return 1;
}

int LuaDeleteSaveSlot(lua_State* state)
{
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    if (slot < 0 || slot > 7) { lua_pushboolean(state, 0); return 1; }
    std::string directory;
    if (!ResolveSaveDirectory(directory)) { lua_pushboolean(state, 0); return 1; }
    std::string path = SaveSlotPath(directory, slot);
    if (!fs::Exists(path)) { lua_pushboolean(state, 0); return 1; }
    bool ok = DeleteFileA(path.c_str()) != 0;
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaGetSaveDirectory(lua_State* state)
{
    std::string directory;
    if (!ResolveSaveDirectory(directory)) { lua_pushnil(state); return 1; }
    lua_pushlstring(state, directory.data(), directory.size());
    return 1;
}

int LuaSaveGame(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    bool accepted = engine && engine->Actions().RequestSaveGame(slot);
    lua_pushboolean(state, accepted ? 1 : 0);
    return 1;
}

int LuaCancelSaveGame(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    if (engine) engine->Actions().CancelSaveGame();
    return 0;
}

int LuaGetSaveStatus(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    const char* status = engine ? GameActions::SaveStatusName(engine->Actions().GetSaveStatus()) : "unknown";
    lua_pushstring(state, status);
    return 1;
}

int LuaGameGetZoneName(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_name_of_zone", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    std::string name;
    if (!ScmBridge::ScriptString(outputs[0], name)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushlstring(state, name.data(), name.size());
    return 1;
}

int LuaGetPlayerZone(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    if (!engine) { lua_pushnil(state); return 1; }
    float x = 0.0f, y = 0.0f, z = 0.0f;
    uint32_t handle = 0;
    bool got = GetPlayerHandle(engine, handle) && CallGetCoordinates("get_char_coordinates", handle, x, y, z);
    if (!got) got = engine->Game().GetPlayerPosition(x, y, z);
    if (!got) { lua_pushnil(state); return 1; }
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_name_of_zone", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    std::string name;
    if (!ScmBridge::ScriptString(outputs[0], name)) { lua_pushnil(state); return 1; }
    lua_pushlstring(state, name.data(), name.size());
    return 1;
}

int LuaLoadSave(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int slot = static_cast<int>(luaL_checkinteger(state, 1));
    bool accepted = engine && engine->Actions().RequestLoadSave(slot);
    lua_pushboolean(state, accepted ? 1 : 0);
    return 1;
}

int LuaCancelLoadSave(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    if (engine) engine->Actions().CancelLoadSave();
    return 0;
}

int LuaGetLoadStatus(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    const char* status = engine ? GameActions::StatusName(engine->Actions().GetLoadStatus()) : "unknown";
    lua_pushstring(state, status);
    return 1;
}

int LuaGetGameState(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    lua_pushinteger(state, engine ? static_cast<lua_Integer>(engine->Game().GameState()) : -1);
    return 1;
}

int LuaIsGameLoaded(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    lua_pushboolean(state, engine && engine->Game().IsGameLoaded() ? 1 : 0);
    return 1;
}

int LuaIsMenuActive(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    lua_pushboolean(state, engine && engine->Game().IsMenuActive() ? 1 : 0);
    return 1;
}

int LuaSkipIntro(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    lua_pushboolean(state, engine && engine->Game().SkipIntro() ? 1 : 0);
    return 1;
}

bool InvokeConditionInt(const char* command, int value, bool& result)
{
    result = false;
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<uint32_t> outputs;
    std::string error;
    return ScmBridge::Invoke(command, { ScmInput::MakeInt(value) }, outputs, &error, 5000, &result);
}

bool InvokeCondition2Ints(const char* command, int a, int b, bool& result)
{
    result = false;
    if (!ScmBridge::IsAvailable()) return false;
    std::vector<uint32_t> outputs;
    std::string error;
    return ScmBridge::Invoke(command, { ScmInput::MakeInt(a), ScmInput::MakeInt(b) }, outputs, &error, 5000, &result);
}

int LuaCharGetCurrentWeapon(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = 0;
    if (!CallGetInt("get_current_char_weapon", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushinteger(state, value);
    return 1;
}

int LuaCharGetAmmoInWeapon(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int weapon = static_cast<int>(luaL_checkinteger(state, 2));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_ammo_in_char_weapon", { ScmInput::MakeInt(handle), ScmInput::MakeInt(weapon) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaCharHasWeapon(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int weapon = static_cast<int>(luaL_checkinteger(state, 2));
    bool result = false;
    bool ok = InvokeCondition2Ints("has_char_got_weapon", handle, weapon, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaPlayerGetCurrentWeapon(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    int32_t value = 0;
    if (!GetPlayerHandle(engine, handle) || !CallGetInt("get_current_char_weapon", handle, value)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, value);
    return 1;
}

int LuaPlayerGetAmmoInWeapon(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int weapon = static_cast<int>(luaL_checkinteger(state, 1));
    uint32_t handle = 0;
    if (!GetPlayerHandle(engine, handle)) { lua_pushnil(state); return 1; }
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_ammo_in_char_weapon", { ScmInput::MakeInt(handle), ScmInput::MakeInt(weapon) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaPlayerHasWeapon(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int weapon = static_cast<int>(luaL_checkinteger(state, 1));
    uint32_t handle = 0;
    bool result = false;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeCondition2Ints("has_char_got_weapon", handle, weapon, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaCarGetColours(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_car_colours", { ScmInput::MakeInt(handle) }, outputs) || outputs.size() < 2) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    lua_pushinteger(state, BitsToInt(outputs[1]));
    return 2;
}

int LuaCarSetColours(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int primary = static_cast<int>(luaL_checkinteger(state, 2));
    int secondary = static_cast<int>(luaL_optinteger(state, 3, primary));
    bool ok = InvokeBool("change_car_colour", { ScmInput::MakeInt(handle), ScmInput::MakeInt(primary), ScmInput::MakeInt(secondary) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaCarIsModel(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int model = static_cast<int>(luaL_checkinteger(state, 2));
    bool result = false;
    bool ok = InvokeCondition2Ints("is_car_model", handle, model, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaIsPointOnScreen(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    float radius = static_cast<float>(luaL_optnumber(state, 4, 0.5));
    bool result = false;
    if (!ScmBridge::IsAvailable()) { lua_pushboolean(state, 0); return 1; }
    std::vector<uint32_t> outputs;
    std::string error;
    bool ok = ScmBridge::Invoke("is_point_on_screen",
        { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z), ScmInput::MakeFloat(radius) },
        outputs, &error, 5000, &result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaGetPlayerWantedLevel(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    int32_t value = 0;
    if (!GetPlayerHandle(engine, handle) || !CallGetInt("store_wanted_level", handle, value)) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, value);
    return 1;
}

int LuaSetPlayerWantedLevel(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int32_t value = static_cast<int32_t>(luaL_checknumber(state, 1));
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeBool("alter_wanted_level", { ScmInput::MakeInt(handle), ScmInput::MakeInt(value) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaIsPlayerInCar(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t car = static_cast<uint32_t>(luaL_checknumber(state, 1));
    uint32_t handle = 0;
    bool result = false;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeCondition2Ints("is_char_in_car", static_cast<int>(handle), static_cast<int>(car), result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaIsPlayerWantedLevelGreater(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int32_t level = static_cast<int32_t>(luaL_checknumber(state, 1));
    uint32_t handle = 0;
    std::vector<uint32_t> outputs;
    bool result = false;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeOutputs("is_wanted_level_greater",
                      { ScmInput::MakeInt(handle), ScmInput::MakeInt(level) }, outputs, &result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaClearPlayerWantedLevel(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeBool("clear_wanted_level", { ScmInput::MakeInt(handle) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaSetMaxWantedLevel(lua_State* state)
{
    int value = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InvokeBool("set_max_wanted_level", { ScmInput::MakeInt(value) }) ? 1 : 0);
    return 1;
}

int LuaPlayerGiveWeapon(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int weapon = static_cast<int>(luaL_checkinteger(state, 1));
    int ammo = static_cast<int>(luaL_optinteger(state, 2, 100));
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeBool("give_weapon_to_char", { ScmInput::MakeInt(handle), ScmInput::MakeInt(weapon), ScmInput::MakeInt(ammo) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaPlayerRemoveWeapons(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeBool("remove_all_char_weapons", { ScmInput::MakeInt(handle) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaPlayerSetCurrentWeapon(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int weapon = static_cast<int>(luaL_checkinteger(state, 1));
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeBool("set_current_char_weapon", { ScmInput::MakeInt(handle), ScmInput::MakeInt(weapon) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaIncreasePlayerMaxHealth(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int value = static_cast<int>(luaL_checkinteger(state, 1));
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeBool("increase_player_max_health", { ScmInput::MakeInt(handle), ScmInput::MakeInt(value) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaIncreasePlayerMaxArmour(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    int value = static_cast<int>(luaL_checkinteger(state, 1));
    uint32_t handle = 0;
    bool ok = GetPlayerHandle(engine, handle) &&
        InvokeBool("increase_player_max_armour", { ScmInput::MakeInt(handle), ScmInput::MakeInt(value) });
    lua_pushboolean(state, ok ? 1 : 0);
    return 1;
}

int LuaCharSetMaxHealth(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int value = static_cast<int>(luaL_checkinteger(state, 2));
    lua_pushboolean(state, InvokeBool("set_char_max_health", { ScmInput::MakeInt(handle), ScmInput::MakeInt(value) }) ? 1 : 0);
    return 1;
}

int LuaCharGiveWeapon(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int weapon = static_cast<int>(luaL_checkinteger(state, 2));
    int ammo = static_cast<int>(luaL_optinteger(state, 3, 100));
    lua_pushboolean(state, InvokeBool("give_weapon_to_char", { ScmInput::MakeInt(handle), ScmInput::MakeInt(weapon), ScmInput::MakeInt(ammo) }) ? 1 : 0);
    return 1;
}

int LuaCharRemoveWeapons(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    lua_pushboolean(state, InvokeBool("remove_all_char_weapons", { ScmInput::MakeInt(handle) }) ? 1 : 0);
    return 1;
}

int LuaCharSetFrozen(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool frozen = lua_toboolean(state, 2) != 0;
    lua_pushboolean(state, InvokeBool("freeze_char_position", { ScmInput::MakeInt(handle), ScmInput::MakeInt(frozen ? 1 : 0) }) ? 1 : 0);
    return 1;
}

int LuaBlipAddForCoord(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("add_blip_for_coord", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(outputs[0]));
    return 1;
}

int LuaBlipAddForChar(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("add_blip_for_char", { ScmInput::MakeInt(handle) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(outputs[0]));
    return 1;
}

int LuaBlipAddForObject(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("add_blip_for_object", { ScmInput::MakeInt(handle) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(outputs[0]));
    return 1;
}

int LuaBlipAddSpriteForCoord(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    int icon = static_cast<int>(luaL_checkinteger(state, 4));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("add_sprite_blip_for_coord", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z), ScmInput::MakeInt(icon) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(outputs[0]));
    return 1;
}

int LuaBlipSetColor(lua_State* state)
{
    uint32_t blip = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int color = static_cast<int>(luaL_checkinteger(state, 2));
    lua_pushboolean(state, InvokeBool("change_blip_colour", { ScmInput::MakeInt(blip), ScmInput::MakeInt(color) }) ? 1 : 0);
    return 1;
}

int LuaBlipSetScale(lua_State* state)
{
    uint32_t blip = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int scale = static_cast<int>(luaL_checkinteger(state, 2));
    lua_pushboolean(state, InvokeBool("change_blip_scale", { ScmInput::MakeInt(blip), ScmInput::MakeInt(scale) }) ? 1 : 0);
    return 1;
}

int LuaBlipSetDimmed(lua_State* state)
{
    uint32_t blip = static_cast<uint32_t>(luaL_checknumber(state, 1));
    bool dimmed = lua_toboolean(state, 2) != 0;
    lua_pushboolean(state, InvokeBool("dim_blip", { ScmInput::MakeInt(blip), ScmInput::MakeInt(dimmed ? 1 : 0) }) ? 1 : 0);
    return 1;
}

int LuaBlipSetDisplay(lua_State* state)
{
    uint32_t blip = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int display = static_cast<int>(luaL_checkinteger(state, 2));
    lua_pushboolean(state, InvokeBool("change_blip_display", { ScmInput::MakeInt(blip), ScmInput::MakeInt(display) }) ? 1 : 0);
    return 1;
}

int LuaGetTimeOfDay(lua_State* state)
{
    if (!ScmBridge::IsAvailable()) { lua_pushnil(state); return 1; }
    std::vector<uint32_t> outputs;
    std::string error;
    if (!ScmBridge::Invoke("get_time_of_day", {}, outputs, &error, 5000) || outputs.size() < 2) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    lua_pushinteger(state, BitsToInt(outputs[1]));
    return 2;
}

int LuaIsModelLoaded(lua_State* state)
{
    int model = static_cast<int>(luaL_checkinteger(state, 1));
    bool loaded = false;
    bool ok = InvokeConditionInt("has_model_loaded", model, loaded);
    lua_pushboolean(state, (ok && loaded) ? 1 : 0);
    return 1;
}

int LuaMarkModelAsNoLongerNeeded(lua_State* state)
{
    int model = static_cast<int>(luaL_checkinteger(state, 1));
    lua_pushboolean(state, InvokeBool("mark_model_as_no_longer_needed", { ScmInput::MakeInt(model) }) ? 1 : 0);
    return 1;
}

int LuaPlaySoundAt(lua_State* state)
{
    float x = static_cast<float>(luaL_checknumber(state, 1));
    float y = static_cast<float>(luaL_checknumber(state, 2));
    float z = static_cast<float>(luaL_checknumber(state, 3));
    int soundId = static_cast<int>(luaL_checkinteger(state, 4));
    lua_pushboolean(state, InvokeBool("add_one_off_sound", { ScmInput::MakeFloat(x), ScmInput::MakeFloat(y), ScmInput::MakeFloat(z), ScmInput::MakeInt(soundId) }) ? 1 : 0);
    return 1;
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
    lua_pushboolean(state, engine && engine->Game().IsGamePlaying() ? 1 : 0);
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
DEFINE_CHAR_CONDITION(LuaIsCharOnScreen, "is_char_on_screen")
DEFINE_CHAR_CONDITION(LuaIsCharShooting, "is_char_shooting")
DEFINE_CHAR_CONDITION(LuaIsCharStopped, "is_char_stopped")
DEFINE_CHAR_CONDITION(LuaIsCharInControl, "is_char_in_control")
DEFINE_CHAR_CONDITION(LuaIsCharInWater, "is_char_in_water")
DEFINE_CHAR_CONDITION(LuaIsCharDrowning, "is_char_drowning_in_water")
DEFINE_CHAR_CONDITION(LuaIsCharOnFire, "is_char_on_fire")
DEFINE_CHAR_CONDITION(LuaIsCharDucking, "is_char_ducking")

#undef DEFINE_CHAR_CONDITION

#define DEFINE_CAR_CONDITION(fnName, command) \
    int fnName(lua_State* state) \
    { \
        uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1)); \
        bool result = false; \
        if (!CallCondition(command, handle, result)) { lua_pushboolean(state, 0); return 1; } \
        lua_pushboolean(state, result ? 1 : 0); \
        return 1; \
    }

DEFINE_CAR_CONDITION(LuaIsCarOnScreen, "is_car_on_screen")
DEFINE_CAR_CONDITION(LuaIsCarDead, "is_car_dead")
DEFINE_CAR_CONDITION(LuaIsCarOnFire, "is_car_on_fire")
DEFINE_CAR_CONDITION(LuaIsCarUpsidedown, "is_car_upsidedown")
DEFINE_CAR_CONDITION(LuaIsCarStuck, "is_car_stuck")
DEFINE_CAR_CONDITION(LuaIsCarVisiblyDamaged, "is_car_visibly_damaged")
DEFINE_CAR_CONDITION(LuaIsCarInWater, "is_car_in_water")
DEFINE_CAR_CONDITION(LuaIsCarStopped, "is_car_stopped")
DEFINE_CAR_CONDITION(LuaIsCarInAir, "is_car_in_air_proper")

#undef DEFINE_CAR_CONDITION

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

int LuaCharIsInCar(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    uint32_t car = static_cast<uint32_t>(luaL_checknumber(state, 2));
    bool result = false;
    bool ok = InvokeCondition2Ints("is_char_in_car", static_cast<int>(handle), static_cast<int>(car), result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaCharIsInModel(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int model = static_cast<int>(luaL_checkinteger(state, 2));
    bool result = false;
    bool ok = InvokeCondition2Ints("is_char_in_model", static_cast<int>(handle), model, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaCharIsModel(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int model = static_cast<int>(luaL_checkinteger(state, 2));
    bool result = false;
    bool ok = InvokeCondition2Ints("is_char_model", static_cast<int>(handle), model, result);
    lua_pushboolean(state, (ok && result) ? 1 : 0);
    return 1;
}

int LuaCarGetDriver(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_driver_of_car", { ScmInput::MakeInt(handle) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    uint32_t driver = static_cast<uint32_t>(outputs[0]);
    if (!driver || driver == 0xFFFFFFFFu) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, static_cast<lua_Number>(driver));
    return 1;
}

int LuaCarGetPassenger(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int seat = static_cast<int>(luaL_checkinteger(state, 2));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_char_in_car_passenger_seat",
                       { ScmInput::MakeInt(handle), ScmInput::MakeInt(seat) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    uint32_t passenger = static_cast<uint32_t>(outputs[0]);
    if (!passenger || passenger == 0xFFFFFFFFu) { lua_pushnil(state); return 1; }
    lua_pushnumber(state, static_cast<lua_Number>(passenger));
    return 1;
}

int LuaCarGetPassengerCount(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_number_of_passengers", { ScmInput::MakeInt(handle) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaCarGetMaxPassengerCount(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    std::vector<uint32_t> outputs;
    if (!InvokeOutputs("get_maximum_number_of_passengers", { ScmInput::MakeInt(handle) }, outputs) || outputs.empty()) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushinteger(state, BitsToInt(outputs[0]));
    return 1;
}

int LuaGetCarMaxHealth(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = 0;
    if (!CallGetInt("get_car_max_health", handle, value)) { lua_pushnil(state); return 1; }
    lua_pushinteger(state, value);
    return 1;
}

int LuaSetCarMaxHealth(lua_State* state)
{
    uint32_t handle = static_cast<uint32_t>(luaL_checknumber(state, 1));
    int32_t value = static_cast<int32_t>(luaL_checknumber(state, 2));
    lua_pushboolean(state, CallSetInt("set_car_max_health", handle, value) ? 1 : 0);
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

void PushPerfCounter(lua_State* state, const char* name, const char* prefix, const PerfCounter& counter)
{
    lua_pushnumber(state, static_cast<lua_Number>(counter.count.load(std::memory_order_relaxed)));
    lua_setfield(state, -2, (std::string(prefix) + "Count").c_str());
    lua_pushnumber(state, counter.AverageMs());
    lua_setfield(state, -2, (std::string(prefix) + "AvgMs").c_str());
    lua_pushnumber(state, counter.MaxMs());
    lua_setfield(state, -2, (std::string(prefix) + "MaxMs").c_str());
    (void)name;
}

int LuaGameGetPerformanceStats(lua_State* state)
{
    ScriptEngine* engine = UpvalueEngine(state);
    const PerfStats& stats = PerfStats::Instance();
    lua_newtable(state);
    PushPerfCounter(state, "tick", "tick", stats.tick);
    PushPerfCounter(state, "gameplayPoll", "gameplayPoll", stats.gameplayPoll);
    PushPerfCounter(state, "scmInvoke", "scmInvoke", stats.scmInvoke);
    if (engine) {
        lua_pushinteger(state, static_cast<lua_Integer>(engine->Events().TrackedPeds().size()));
        lua_setfield(state, -2, "trackedPeds");
        lua_pushinteger(state, static_cast<lua_Integer>(engine->Events().TrackedVehicles().size()));
        lua_setfield(state, -2, "trackedVehicles");
        lua_pushinteger(state, static_cast<lua_Integer>(engine->Events().TrackedObjects().size()));
        lua_setfield(state, -2, "trackedObjects");
        lua_pushinteger(state, static_cast<lua_Integer>(engine->GetScripts().size()));
        lua_setfield(state, -2, "scriptCount");
    }
    return 1;
}

int LuaGameResetPerformanceStats(lua_State* state)
{
    PerfStats::Instance().Reset();
    lua_pushboolean(state, 1);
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
    lua_newtable(state);
    int hudTable = lua_gettop(state);
    lua_newtable(state);
    int blipTable = lua_gettop(state);
    lua_newtable(state);
    int objectTable = lua_gettop(state);
    lua_newtable(state);
    int pickupTable = lua_gettop(state);
    lua_newtable(state);
    int missionTable = lua_gettop(state);
    lua_newtable(state);
    int audioTable = lua_gettop(state);
    lua_newtable(state);
    int interiorTable = lua_gettop(state);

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

    bind("setPlayerFrozen", &LuaSetPlayerFrozen, playerTable);
    bind("freezePlayer", &LuaSetPlayerFrozen, playerTable);
    bind("setPlayerFastReload", &LuaSetPlayerFastReload, playerTable);
    bind("setPlayerInfiniteSprint", &LuaSetPlayerInfiniteSprint, playerTable);
    bind("setPlayerNeverTired", &LuaSetPlayerInfiniteSprint, playerTable);
    bind("setPlayerControlEnabled", &LuaSetPlayerControlEnabled, playerTable);
    RegisterField(state, playerTable, "setFrozen", &LuaSetPlayerFrozen, engine);
    RegisterField(state, playerTable, "setFastReload", &LuaSetPlayerFastReload, engine);
    RegisterField(state, playerTable, "setInfiniteSprint", &LuaSetPlayerInfiniteSprint, engine);
    RegisterField(state, playerTable, "setNeverTired", &LuaSetPlayerInfiniteSprint, engine);
    RegisterField(state, playerTable, "setControlEnabled", &LuaSetPlayerControlEnabled, engine);

    RegisterField(state, hudTable, "setVisible", &LuaHudSetVisible, engine);
    RegisterField(state, hudTable, "setRadarVisible", &LuaHudSetRadarVisible, engine);

    RegisterField(state, playerTable, "getWantedLevel", &LuaGetPlayerWantedLevel, engine);
    RegisterField(state, playerTable, "setWantedLevel", &LuaSetPlayerWantedLevel, engine);
    RegisterField(state, playerTable, "clearWantedLevel", &LuaClearPlayerWantedLevel, engine);
    bind("getPlayerWantedLevel", &LuaGetPlayerWantedLevel, playerTable);
    bind("setPlayerWantedLevel", &LuaSetPlayerWantedLevel, playerTable);
    bind("clearPlayerWantedLevel", &LuaClearPlayerWantedLevel, playerTable);
    bind("isPlayerWantedLevelGreater", &LuaIsPlayerWantedLevelGreater, playerTable);
    bind("isPlayerInCar", &LuaIsPlayerInCar, playerTable);
    RegisterField(state, playerTable, "isInCar", &LuaIsPlayerInCar, engine);
    RegisterField(state, playerTable, "isWantedLevelGreater", &LuaIsPlayerWantedLevelGreater, engine);
    bind("getPlayerCurrentWeapon", &LuaPlayerGetCurrentWeapon, playerTable);
    bind("getPlayerAmmoInWeapon", &LuaPlayerGetAmmoInWeapon, playerTable);
    bind("hasPlayerWeapon", &LuaPlayerHasWeapon, playerTable);
    bind("getCharCurrentWeapon", &LuaCharGetCurrentWeapon, charTable);
    bind("getCharAmmoInWeapon", &LuaCharGetAmmoInWeapon, charTable);
    bind("hasCharWeapon", &LuaCharHasWeapon, charTable);
    RegisterField(state, playerTable, "giveWeapon", &LuaPlayerGiveWeapon, engine);
    RegisterField(state, playerTable, "removeWeapons", &LuaPlayerRemoveWeapons, engine);
    RegisterField(state, playerTable, "setCurrentWeapon", &LuaPlayerSetCurrentWeapon, engine);
    RegisterField(state, playerTable, "increaseMaxHealth", &LuaIncreasePlayerMaxHealth, engine);
    RegisterField(state, playerTable, "increaseMaxArmour", &LuaIncreasePlayerMaxArmour, engine);
    RegisterField(state, playerTable, "increaseMaxArmor", &LuaIncreasePlayerMaxArmour, engine);
    bind("setMaxWantedLevel", &LuaSetMaxWantedLevel, playerTable);

    bind("requestModel", &LuaRequestModel, -1);
    bind("clearArea", &LuaClearArea, -1);
    bind("setTimeOfDay", &LuaSetTimeOfDay, -1);
    bind("forceWeatherNow", &LuaForceWeatherNow, -1);
    bind("forceWeather", &LuaForceWeather, -1);
    bind("releaseWeather", &LuaReleaseWeather, -1);
    bind("addExplosion", &LuaAddExplosion, -1);

    bind("charExists", &LuaCharExists, charTable);
    RegisterField(state, charTable, "exists", &LuaCharExists, engine);
    RegisterField(state, charTable, "delete", &LuaCharDelete, engine);
    RegisterField(state, charTable, "setAccuracy", &LuaCharSetAccuracy, engine);
    RegisterField(state, charTable, "killOnFoot", &LuaCharKillOnFoot, engine);
    RegisterField(state, charTable, "setForcedThreat", &LuaCharForcedThreat, engine);
    RegisterField(state, charTable, "addArmour", &LuaCharAddArmour, engine);
    RegisterField(state, charTable, "addArmor", &LuaCharAddArmour, engine);
    RegisterField(state, charTable, "setMaxHealth", &LuaCharSetMaxHealth, engine);
    RegisterField(state, charTable, "giveWeapon", &LuaCharGiveWeapon, engine);
    RegisterField(state, charTable, "removeWeapons", &LuaCharRemoveWeapons, engine);
    RegisterField(state, charTable, "setFrozen", &LuaCharSetFrozen, engine);
    RegisterField(state, charTable, "getCurrentWeapon", &LuaCharGetCurrentWeapon, engine);
    RegisterField(state, charTable, "getAmmoInWeapon", &LuaCharGetAmmoInWeapon, engine);
    RegisterField(state, charTable, "hasWeapon", &LuaCharHasWeapon, engine);
    RegisterField(state, playerTable, "getCurrentWeapon", &LuaPlayerGetCurrentWeapon, engine);
    RegisterField(state, playerTable, "getAmmoInWeapon", &LuaPlayerGetAmmoInWeapon, engine);
    RegisterField(state, playerTable, "hasWeapon", &LuaPlayerHasWeapon, engine);
    RegisterField(state, carTable, "getColours", &LuaCarGetColours, engine);
    RegisterField(state, carTable, "getColors", &LuaCarGetColours, engine);
    RegisterField(state, carTable, "setColours", &LuaCarSetColours, engine);
    RegisterField(state, carTable, "setColors", &LuaCarSetColours, engine);
    RegisterField(state, carTable, "setColour", &LuaCarSetColours, engine);
    RegisterField(state, carTable, "setColor", &LuaCarSetColours, engine);
    RegisterField(state, carTable, "isModel", &LuaCarIsModel, engine);
    RegisterField(state, carTable, "getModel", &LuaGetCarModel, engine);
    RegisterField(state, carTable, "getPos", &LuaGetCarPos, engine);
    RegisterField(state, carTable, "getCoordinates", &LuaGetCarPos, engine);
    RegisterField(state, carTable, "setPos", &LuaSetCarPos, engine);
    RegisterField(state, carTable, "setCoordinates", &LuaSetCarPos, engine);
    RegisterField(state, carTable, "getHealth", &LuaGetCarHealth, engine);
    RegisterField(state, carTable, "setHealth", &LuaSetCarHealth, engine);
    RegisterField(state, carTable, "getHeading", &LuaGetCarHeading, engine);
    RegisterField(state, carTable, "setHeading", &LuaSetCarHeading, engine);
    RegisterField(state, carTable, "getSpeed", &LuaGetCarSpeed, engine);
    RegisterField(state, carTable, "getMaxHealth", &LuaGetCarMaxHealth, engine);
    RegisterField(state, carTable, "setMaxHealth", &LuaSetCarMaxHealth, engine);
    RegisterField(state, carTable, "getDriver", &LuaCarGetDriver, engine);
    RegisterField(state, carTable, "getPassenger", &LuaCarGetPassenger, engine);
    RegisterField(state, carTable, "getPassengerCount", &LuaCarGetPassengerCount, engine);
    RegisterField(state, carTable, "getMaxPassengerCount", &LuaCarGetMaxPassengerCount, engine);
    RegisterField(state, playerTable, "getPos", &LuaGetPlayerPos, engine);
    RegisterField(state, playerTable, "getCoordinates", &LuaGetPlayerPos, engine);
    RegisterField(state, playerTable, "setPos", &LuaSetPlayerPos, engine);
    RegisterField(state, playerTable, "setCoordinates", &LuaSetPlayerPos, engine);
    RegisterField(state, playerTable, "getPointer", &LuaGetPlayerPed, engine);
    RegisterField(state, playerTable, "getChar", &LuaGetPlayerChar, engine);
    RegisterField(state, playerTable, "getHealth", &LuaGetPlayerHealth, engine);
    RegisterField(state, playerTable, "setHealth", &LuaSetPlayerHealth, engine);
    RegisterField(state, playerTable, "getArmour", &LuaGetPlayerArmour, engine);
    RegisterField(state, playerTable, "getArmor", &LuaGetPlayerArmour, engine);
    RegisterField(state, playerTable, "getHeading", &LuaGetPlayerHeading, engine);
    RegisterField(state, playerTable, "setHeading", &LuaSetPlayerHeading, engine);
    RegisterField(state, playerTable, "getCar", &LuaGetPlayerCar, engine);
    RegisterField(state, playerTable, "isPlaying", &LuaIsPlayerPlaying, engine);
    RegisterField(state, playerTable, "getMoney", &LuaGetPlayerMoney, engine);
    RegisterField(state, playerTable, "setMoney", &LuaSetPlayerMoney, engine);
    RegisterField(state, playerTable, "addMoney", &LuaAddPlayerMoney, engine);
    RegisterField(state, charTable, "getPos", &LuaGetCharPos, engine);
    RegisterField(state, charTable, "getCoordinates", &LuaGetCharPos, engine);
    RegisterField(state, charTable, "setPos", &LuaSetCharPos, engine);
    RegisterField(state, charTable, "setCoordinates", &LuaSetCharPos, engine);
    RegisterField(state, charTable, "getPointer", &LuaGetCharPointer, engine);
    RegisterField(state, charTable, "getHealth", &LuaGetCharHealth, engine);
    RegisterField(state, charTable, "setHealth", &LuaSetCharHealth, engine);
    RegisterField(state, charTable, "getArmour", &LuaGetCharArmour, engine);
    RegisterField(state, charTable, "getArmor", &LuaGetCharArmour, engine);
    RegisterField(state, charTable, "getHeading", &LuaGetCharHeading, engine);
    RegisterField(state, charTable, "setHeading", &LuaSetCharHeading, engine);
    RegisterField(state, charTable, "getCar", &LuaGetCharCar, engine);
    RegisterField(state, charTable, "isOnFoot", &LuaIsCharOnFoot, engine);
    RegisterField(state, charTable, "isInAnyCar", &LuaIsCharInAnyCar, engine);
    RegisterField(state, charTable, "isDead", &LuaIsCharDead, engine);
    RegisterField(state, charTable, "isAlive", &LuaIsCharStillAlive, engine);
    RegisterField(state, charTable, "isOnScreen", &LuaIsCharOnScreen, engine);
    RegisterField(state, charTable, "isShooting", &LuaIsCharShooting, engine);
    RegisterField(state, charTable, "isStopped", &LuaIsCharStopped, engine);
    RegisterField(state, charTable, "isInControl", &LuaIsCharInControl, engine);
    RegisterField(state, charTable, "isInWater", &LuaIsCharInWater, engine);
    RegisterField(state, charTable, "isDrowning", &LuaIsCharDrowning, engine);
    RegisterField(state, charTable, "isOnFire", &LuaIsCharOnFire, engine);
    RegisterField(state, charTable, "isDucking", &LuaIsCharDucking, engine);
    RegisterField(state, charTable, "isInCar", &LuaCharIsInCar, engine);
    RegisterField(state, charTable, "isInModel", &LuaCharIsInModel, engine);
    RegisterField(state, charTable, "isModel", &LuaCharIsModel, engine);
    RegisterField(state, carTable, "isOnScreen", &LuaIsCarOnScreen, engine);
    RegisterField(state, carTable, "isDead", &LuaIsCarDead, engine);
    RegisterField(state, carTable, "isOnFire", &LuaIsCarOnFire, engine);
    RegisterField(state, carTable, "isUpsidedown", &LuaIsCarUpsidedown, engine);
    RegisterField(state, carTable, "isStuck", &LuaIsCarStuck, engine);
    RegisterField(state, carTable, "isVisiblyDamaged", &LuaIsCarVisiblyDamaged, engine);
    RegisterField(state, carTable, "isInWater", &LuaIsCarInWater, engine);
    RegisterField(state, carTable, "isStopped", &LuaIsCarStopped, engine);
    RegisterField(state, carTable, "isInAir", &LuaIsCarInAir, engine);
    RegisterField(state, carTable, "create", &LuaCarCreate, engine);
    RegisterField(state, carTable, "spawn", &LuaCarCreate, engine);
    RegisterField(state, charTable, "create", &LuaCharCreate, engine);
    RegisterField(state, charTable, "spawn", &LuaCharCreate, engine);
    RegisterField(state, gameTable, "loadModel", &LuaGameLoadModel, engine);
    RegisterField(state, gameTable, "requestModelAndWait", &LuaGameLoadModel, engine);
    bind("spawnCar", &LuaCarCreate, -1);
    bind("spawnChar", &LuaCharCreate, -1);

    RegisterField(state, carTable, "exists", &LuaCarExists, engine);
    RegisterField(state, carTable, "delete", &LuaCarDelete, engine);

    RegisterField(state, playerTable, "addArmour", &LuaPlayerAddArmour, engine);
    RegisterField(state, playerTable, "addArmor", &LuaPlayerAddArmour, engine);

    RegisterField(state, blipTable, "addForCar", &LuaAddBlipForCar, engine);
    RegisterField(state, blipTable, "addForCoord", &LuaBlipAddForCoord, engine);
    RegisterField(state, blipTable, "addForChar", &LuaBlipAddForChar, engine);
    RegisterField(state, blipTable, "addForObject", &LuaBlipAddForObject, engine);
    RegisterField(state, blipTable, "addSpriteForCoord", &LuaBlipAddSpriteForCoord, engine);
    RegisterField(state, blipTable, "setColor", &LuaBlipSetColor, engine);
    RegisterField(state, blipTable, "setScale", &LuaBlipSetScale, engine);
    RegisterField(state, blipTable, "setDimmed", &LuaBlipSetDimmed, engine);
    RegisterField(state, blipTable, "setDisplay", &LuaBlipSetDisplay, engine);
    RegisterField(state, blipTable, "remove", &LuaRemoveBlip, engine);
    RegisterField(state, blipTable, "clearAll", &LuaClearAllBlips, engine);
    bind("addBlipForCar", &LuaAddBlipForCar, -1);
    bind("addBlipForCoord", &LuaBlipAddForCoord, -1);
    bind("removeBlip", &LuaRemoveBlip, -1);
    bind("clearAllRadarBlips", &LuaClearAllBlips, -1);

    bind("createObject", &LuaObjectCreate, objectTable);
    bind("createObjectNoOffset", &LuaObjectCreateNoOffset, objectTable);
    RegisterField(state, objectTable, "create", &LuaObjectCreate, engine);
    RegisterField(state, objectTable, "createNoOffset", &LuaObjectCreateNoOffset, engine);
    RegisterField(state, objectTable, "exists", &LuaObjectExists, engine);
    RegisterField(state, objectTable, "delete", &LuaObjectDelete, engine);
    RegisterField(state, objectTable, "getPos", &LuaObjectGetPos, engine);
    RegisterField(state, objectTable, "getCoordinates", &LuaObjectGetPos, engine);
    RegisterField(state, objectTable, "setPos", &LuaObjectSetPos, engine);
    RegisterField(state, objectTable, "setCoordinates", &LuaObjectSetPos, engine);
    RegisterField(state, objectTable, "getHeading", &LuaObjectGetHeading, engine);
    RegisterField(state, objectTable, "setHeading", &LuaObjectSetHeading, engine);
    RegisterField(state, objectTable, "setVelocity", &LuaObjectSetVelocity, engine);
    RegisterField(state, objectTable, "addVelocity", &LuaObjectAddVelocity, engine);
    RegisterField(state, objectTable, "setCollision", &LuaObjectSetCollision, engine);
    RegisterField(state, objectTable, "setDynamic", &LuaObjectSetDynamic, engine);
    RegisterField(state, objectTable, "setDrawLast", &LuaObjectSetDrawLast, engine);
    RegisterField(state, objectTable, "markAsNoLongerNeeded", &LuaObjectMarkNoLongerNeeded, engine);
    RegisterField(state, objectTable, "dontRemove", &LuaObjectDontRemove, engine);
    RegisterField(state, objectTable, "isOnScreen", &LuaObjectIsOnScreen, engine);
    RegisterField(state, objectTable, "getHealth", &LuaObjectGetHealth, engine);
    RegisterField(state, objectTable, "isInWater", &LuaObjectIsInWater, engine);
    RegisterField(state, objectTable, "isAlive", &LuaObjectIsAlive, engine);
    RegisterField(state, objectTable, "setHealth", &LuaObjectSetHealth, engine);
    bind("deleteObject", &LuaObjectDelete, objectTable);
    bind("doesObjectExist", &LuaObjectExists, objectTable);
    bind("getObjectPos", &LuaObjectGetPos, objectTable);
    bind("setObjectPos", &LuaObjectSetPos, objectTable);
    bind("getObjectHeading", &LuaObjectGetHeading, objectTable);
    bind("setObjectHeading", &LuaObjectSetHeading, objectTable);

    RegisterField(state, pickupTable, "create", &LuaPickupCreate, engine);
    RegisterField(state, pickupTable, "createMoney", &LuaPickupCreateMoney, engine);
    RegisterField(state, pickupTable, "createWithAmmo", &LuaPickupCreateWithAmmo, engine);
    RegisterField(state, pickupTable, "hasBeenCollected", &LuaPickupHasBeenCollected, engine);
    RegisterField(state, pickupTable, "remove", &LuaPickupRemove, engine);
    RegisterField(state, pickupTable, "addBlip", &LuaPickupAddBlip, engine);

    RegisterField(state, missionTable, "canPlayerStart", &LuaMissionCanPlayerStart, engine);
    RegisterField(state, missionTable, "isMissionScript", &LuaMissionIsMissionScript, engine);
    RegisterField(state, missionTable, "registerGiven", &LuaMissionRegisterGiven, engine);
    RegisterField(state, missionTable, "registerPassed", &LuaMissionRegisterPassed, engine);
    RegisterField(state, missionTable, "registerOddjobPassed", &LuaMissionRegisterOddjobPassed, engine);
    RegisterField(state, missionTable, "setTotalMissions", &LuaMissionSetTotal, engine);
    RegisterField(state, missionTable, "playPassedTune", &LuaMissionPlayPassedTune, engine);
    RegisterField(state, missionTable, "loadText", &LuaMissionLoadText, engine);
    RegisterField(state, missionTable, "restartCritical", &LuaMissionRestartCritical, engine);

    RegisterField(state, audioTable, "playAt", &LuaPlaySoundAt, engine);
    RegisterField(state, audioTable, "playContinuous", &LuaAudioPlayContinuous, engine);
    RegisterField(state, audioTable, "stop", &LuaAudioStop, engine);
    RegisterField(state, audioTable, "getRadioChannel", &LuaAudioGetRadioChannel, engine);
    RegisterField(state, audioTable, "setRadioChannel", &LuaAudioSetRadioChannel, engine);
    RegisterField(state, audioTable, "playPoliceRadio", &LuaAudioPlayPoliceRadio, engine);
    RegisterField(state, audioTable, "hasMissionAudioLoaded", &LuaAudioHasMissionAudioLoaded, engine);
    RegisterField(state, audioTable, "hasMissionAudioFinished", &LuaAudioHasMissionAudioFinished, engine);
    RegisterField(state, audioTable, "getFreeMissionAudioSlot", &LuaAudioGetFreeMissionAudioSlot, engine);
    RegisterField(state, audioTable, "getMissionAudioBusyCount", &LuaAudioGetMissionAudioBusyCount, engine);
    RegisterField(state, audioTable, "loadMissionAudio", &LuaAudioLoadMissionAudio, engine);
    RegisterField(state, audioTable, "playMissionAudio", &LuaAudioPlayMissionAudio, engine);
    RegisterField(state, audioTable, "setMissionAudioPosition", &LuaAudioSetMissionAudioPosition, engine);
    RegisterField(state, audioTable, "clearMissionAudio", &LuaAudioClearMissionAudio, engine);
    RegisterField(state, audioTable, "getMissionAudioDuration", &LuaAudioGetMissionAudioDuration, engine);

    RegisterField(state, interiorTable, "getRadius", &LuaInteriorGetRadius, engine);
    RegisterField(state, interiorTable, "getPosition", &LuaInteriorGetPosition, engine);

    bind("getGameTimer", &LuaGetGameTimer, -1);
    bind("getGroundZ", &LuaGetGroundZ, -1);

    RegisterField(state, gameTable, "getState", &LuaGetGameState, engine);
    RegisterField(state, gameTable, "getGameState", &LuaGetGameState, engine);
    RegisterField(state, gameTable, "isGameLoaded", &LuaIsGameLoaded, engine);
    RegisterField(state, gameTable, "isLoaded", &LuaIsGameLoaded, engine);
    RegisterField(state, gameTable, "isMenuActive", &LuaIsMenuActive, engine);
    RegisterField(state, gameTable, "skipIntro", &LuaSkipIntro, engine);
    RegisterField(state, gameTable, "loadSave", &LuaLoadSave, engine);
    RegisterField(state, gameTable, "cancelLoadSave", &LuaCancelLoadSave, engine);
    RegisterField(state, gameTable, "getLoadStatus", &LuaGetLoadStatus, engine);
    RegisterField(state, gameTable, "saveGame", &LuaSaveGame, engine);
    RegisterField(state, gameTable, "cancelSaveGame", &LuaCancelSaveGame, engine);
    RegisterField(state, gameTable, "getSaveStatus", &LuaGetSaveStatus, engine);
    bind("getTimeOfDay", &LuaGetTimeOfDay, -1);
    bind("getPerformanceStats", &LuaGameGetPerformanceStats, -1);
    bind("resetPerformanceStats", &LuaGameResetPerformanceStats, -1);
    RegisterField(state, gameTable, "isModelLoaded", &LuaIsModelLoaded, engine);
    RegisterField(state, gameTable, "markModelAsNoLongerNeeded", &LuaMarkModelAsNoLongerNeeded, engine);
    RegisterField(state, gameTable, "releaseModel", &LuaMarkModelAsNoLongerNeeded, engine);
    RegisterField(state, gameTable, "playSoundAt", &LuaPlaySoundAt, engine);
    RegisterField(state, gameTable, "isPointOnScreen", &LuaIsPointOnScreen, engine);
    bind("getZoneName", &LuaGameGetZoneName, -1);
    bind("isSaveSlotValid", &LuaIsSaveSlotValid, -1);
    bind("trackPed", &LuaTrackPed, -1);
    bind("untrackPed", &LuaUntrackPed, -1);
    bind("trackVehicle", &LuaTrackVehicle, -1);
    bind("untrackVehicle", &LuaUntrackVehicle, -1);
    bind("trackObject", &LuaTrackObject, -1);
    bind("untrackObject", &LuaUntrackObject, -1);
    bind("setGlobalEntityEvents", &LuaGameSetGlobalEntityEvents, -1);
    bind("getGlobalEntityEvents", &LuaGameGetGlobalEntityEvents, -1);
    bind("getPeds", &LuaGameGetPeds, -1);
    bind("getNearbyPeds", &LuaGameGetNearbyPeds, -1);
    bind("getTrackedPeds", &LuaGameGetTrackedPeds, -1);
    bind("getTrackedVehicles", &LuaGameGetTrackedVehicles, -1);
    bind("getVehicles", &LuaGameGetVehicles, -1);
    bind("getObjects", &LuaGameGetObjects, -1);
    bind("getTrackedObjects", &LuaGameGetTrackedObjects, -1);
    bind("getNearbyVehicles", &LuaGameGetNearbyVehicles, -1);
    bind("getNearbyObjects", &LuaGameGetNearbyObjects, -1);
    bind("getSaveSlotInfo", &LuaGetSaveSlotInfo, -1);
    bind("deleteSaveSlot", &LuaDeleteSaveSlot, -1);
    bind("getSaveDirectory", &LuaGetSaveDirectory, -1);
    bind("getPlayerZone", &LuaGetPlayerZone, playerTable);
    RegisterField(state, playerTable, "getZone", &LuaGetPlayerZone, engine);

    lua_newtable(state);
    int gameStateTable = lua_gettop(state);
    auto gs = [&](const char* name, int value) {
        lua_pushinteger(state, value);
        lua_setfield(state, gameStateTable, name);
    };
    gs("STARTUP", 0);
    gs("INIT_LOGO_MPEG", 1);
    gs("LOGO_MPEG", 2);
    gs("INIT_INTRO_MPEG", 3);
    gs("INTRO_MPEG", 4);
    gs("INIT_ONCE", 5);
    gs("INIT_FRONTEND", 6);
    gs("FRONTEND", 7);
    gs("INIT_PLAYING_GAME", 8);
    gs("PLAYING_GAME", 9);
    lua_setfield(state, gameTable, "state");

    lua_pushvalue(state, playerTable);
    lua_setglobal(state, "player");
    lua_pushvalue(state, charTable);
    lua_setglobal(state, "char");
    lua_pushvalue(state, carTable);
    lua_setglobal(state, "car");
    lua_pushvalue(state, hudTable);
    lua_setglobal(state, "hud");
    lua_pushvalue(state, blipTable);
    lua_setglobal(state, "blip");
    lua_pushvalue(state, objectTable);
    lua_setglobal(state, "object");
    lua_pushvalue(state, pickupTable);
    lua_setglobal(state, "pickup");
    lua_pushvalue(state, missionTable);
    lua_setglobal(state, "mission");
    lua_pushvalue(state, audioTable);
    lua_setglobal(state, "audio");
    lua_pushvalue(state, interiorTable);
    lua_setglobal(state, "interior");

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
    lua_pushvalue(state, hudTable);
    lua_setfield(state, gameTable, "hud");
    lua_pushvalue(state, blipTable);
    lua_setfield(state, gameTable, "blip");
    lua_pushvalue(state, objectTable);
    lua_setfield(state, gameTable, "object");
    lua_pushvalue(state, pickupTable);
    lua_setfield(state, gameTable, "pickup");
    lua_pushvalue(state, missionTable);
    lua_setfield(state, gameTable, "mission");
    lua_pushvalue(state, audioTable);
    lua_setfield(state, gameTable, "audio");
    lua_pushvalue(state, interiorTable);
    lua_setfield(state, gameTable, "interior");

    lua_settop(state, gameTable - 1);
}

} // namespace moonloader
