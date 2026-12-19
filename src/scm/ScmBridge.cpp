#include "ScmBridge.hpp"

#include "lua/LuaScript.hpp"
#include "lua/LuaBinder.hpp"
#include "vcsplugin.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <windows.h>

#include <cstring>
#include <memory>
#include <string>

namespace moonloader {

#include "ScmCommands.inc"

namespace {

constexpr uint16_t kOpcodeSetup = 0x7FFE;
constexpr uint16_t kOpcodeDone = 0x7FFD;
constexpr uint16_t kOpcodeTerminate = 0x0023;

bool PutByte(uint8_t*& p, uint8_t* end, uint8_t v)
{
    if (p >= end) return false;
    *p++ = v;
    return true;
}

uint32_t ReadIntegerBits(lua_State* state, int index, char type)
{
    if (type == 'b') {
        if (lua_isboolean(state, index)) return lua_toboolean(state, index) ? 1u : 0u;
        if (lua_isnil(state, index)) return 0u;
        return lua_tonumber(state, index) != 0.0 ? 1u : 0u;
    }
    if (type == 'f') {
        float value = static_cast<float>(luaL_checknumber(state, index));
        uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }
    if (lua_isboolean(state, index)) return lua_toboolean(state, index) ? 1u : 0u;
    double value = luaL_checknumber(state, index);
    if (type == 'u') {
        uint64_t u = static_cast<uint64_t>(static_cast<int64_t>(value));
        return static_cast<uint32_t>(u);
    }
    int64_t i = static_cast<int64_t>(value);
    return static_cast<uint32_t>(i);
}

void PushOutputValue(lua_State* state, uint32_t bits, char type)
{
    switch (type) {
    case 'f': {
        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(value));
        lua_pushnumber(state, value);
        break;
    }
    case 'b':
        lua_pushboolean(state, bits ? 1 : 0);
        break;
    case 's': {
        const char* text = vcs_script_string(bits);
        if (text && vcs_memory_readable(bits, 1)) {
            lua_pushstring(state, text);
        } else {
            lua_pushnumber(state, static_cast<lua_Number>(bits));
        }
        break;
    }
    case 'u':
        lua_pushnumber(state, static_cast<lua_Number>(bits));
        break;
    case 'i':
    default:
        lua_pushnumber(state, static_cast<lua_Number>(static_cast<int32_t>(bits)));
        break;
    }
}

} // namespace

bool ScmBridge::Initialize(uintptr_t gameBase)
{
    return vcs_script_init(gameBase) != 0;
}

int ScmBridge::InputCount(const ScmCommandInfo& info)
{
    int count = 0;
    int len = static_cast<int>(std::strlen(info.args));
    for (int i = 0; i < len; ++i) {
        if (((info.outputMask >> i) & 1) == 0) ++count;
    }
    return count;
}

void ScmBridge::BindLua(lua_State* state, LuaScript& script)
{
    lua_newtable(state);
    int scmTable = lua_gettop(state);

    for (size_t i = 0; i < g_scmCommandCount; ++i) {
        const ScmCommandInfo* info = &g_scmCommands[i];
        lua_pushstring(state, info->name);
        lua_pushlightuserdata(state, const_cast<ScmCommandInfo*>(info));
        lua_pushcclosure(state, &ScmBridge::LuaDispatch, 1);
        lua_settable(state, scmTable);

        lua_getglobal(state, info->name);
        bool exists = !lua_isnil(state, -1);
        lua_pop(state, 1);
        if (!exists) {
            lua_pushlightuserdata(state, const_cast<ScmCommandInfo*>(info));
            lua_pushcclosure(state, &ScmBridge::LuaDispatch, 1);
            lua_setglobal(state, info->name);
        }
    }

    // Convenience table for commands whose names collide with Lua/core globals (print, wait, ...).
    lua_setglobal(state, "scm");
    (void)script;
}

int ScmBridge::LuaDispatch(lua_State* state)
{
    const auto* info = static_cast<const ScmCommandInfo*>(lua_touserdata(state, lua_upvalueindex(1)));
    if (!info) return luaL_error(state, "invalid SCM command descriptor");

    const char* args = info->args;
    const char* types = info->types;
    int argCount = static_cast<int>(std::strlen(args));
    int typeCount = static_cast<int>(std::strlen(types));

    if (std::strchr(args, 'a')) {
        return luaL_error(state, "%s: variable-length SCM commands are not supported from Lua", info->name);
    }

    int outputCount = 0;
    for (int i = 0; i < argCount; ++i) {
        if ((info->outputMask >> i) & 1) ++outputCount;
    }
    int inputCount = InputCount(*info);
    int provided = lua_gettop(state);
    if (provided != inputCount) {
        return luaL_error(state, "%s expects %d argument(s) (%s), got %d",
                          info->name, inputCount, args, provided);
    }

    VCSScriptRuntime* rt = vcs_script_rt();
    if (!rt || rt->initialized != 1 || !rt->start_new || !rt->scm_block_addr) {
        return luaL_error(state, "%s: SCM script runtime is not initialized", info->name);
    }

    int slotId = -1;
    for (int i = 0; i < VCS_SCRIPT_CALL_SLOTS; ++i) {
        if (InterlockedCompareExchange(&rt->call_slots[i].busy, 1, 0) == 0) {
            slotId = i;
            break;
        }
    }
    if (slotId < 0) {
        return luaL_error(state, "%s: no free SCM call slots", info->name);
    }

    VCSScriptCallSlot* slot = &rt->call_slots[slotId];
    slot->var_count = 0;
    std::memset(slot->vars, 0, sizeof(slot->vars));
    std::memset(slot->out_ptrs, 0, sizeof(slot->out_ptrs));

    std::unique_ptr<uint32_t[]> outputValues;
    if (outputCount > 0) {
        outputValues.reset(new uint32_t[static_cast<size_t>(outputCount)]());
    }

    uint8_t* space = vcs_script_space();
    if (!space) {
        InterlockedExchange(&slot->busy, 0);
        return luaL_error(state, "%s: script space is unavailable", info->name);
    }
    uint32_t ip = VCS_SCRIPT_CALL_BASE + static_cast<uint32_t>(slotId) * VCS_SCRIPT_CALL_SLOT_SIZE;
    if (ip + VCS_SCRIPT_CALL_SLOT_SIZE > vcs_script_space_size()) {
        InterlockedExchange(&slot->busy, 0);
        return luaL_error(state, "%s: script call slot is out of range", info->name);
    }

    uint8_t* p = space + ip;
    uint8_t* end = p + VCS_SCRIPT_CALL_SLOT_SIZE;
    bool ok = true;
    p = vcs_script_put_u16(p, end, kOpcodeSetup);
    if (!p) ok = false;
    if (ok) p = vcs_script_put_imm32(p, end, static_cast<uint32_t>(slotId));
    if (!p) ok = false;
    if (ok) p = vcs_script_put_u16(p, end, info->opcode);
    if (!p) ok = false;

    int inputIndex = 1;
    int outputIndex = 0;
    for (int i = 0; ok && i < argCount; ++i) {
        char arg = args[i];
        char type = i < typeCount ? types[i] : 'i';
        bool isOutput = ((info->outputMask >> i) & 1) != 0;
        if (isOutput) {
            if (slot->var_count >= VCS_SCRIPT_MAX_VARIABLES) { ok = false; break; }
            int var = slot->var_count++;
            slot->vars[var] = 0;
            slot->out_ptrs[var] = &outputValues[static_cast<size_t>(outputIndex++)];
            if (!PutByte(p, end, static_cast<uint8_t>(0x0D + var))) ok = false;
        } else if (arg == 'v') {
            if (slot->var_count >= VCS_SCRIPT_MAX_VARIABLES) { ok = false; break; }
            int var = slot->var_count++;
            slot->vars[var] = ReadIntegerBits(state, inputIndex++, type);
            slot->out_ptrs[var] = nullptr;
            if (!PutByte(p, end, static_cast<uint8_t>(0x0D + var))) ok = false;
        } else if (arg == 'i') {
            uint32_t bits = ReadIntegerBits(state, inputIndex++, type);
            p = vcs_script_put_imm32(p, end, bits);
            if (!p) ok = false;
        } else if (arg == 'f') {
            float value = static_cast<float>(luaL_checknumber(state, inputIndex++));
            uint32_t bits = 0;
            std::memcpy(&bits, &value, sizeof(bits));
            p = vcs_script_put_imm32(p, end, bits);
            if (!p) ok = false;
        } else if (arg == 's') {
            size_t len = 0;
            const char* text = luaL_checklstring(state, inputIndex++, &len);
            if (static_cast<size_t>(end - p) < len + 2) {
                ok = false;
                break;
            }
            *p++ = 0x0A;
            std::memcpy(p, text, len);
            p += len;
            *p++ = '\0';
        } else {
            ok = false;
            break;
        }
    }

    if (ok) p = vcs_script_put_u16(p, end, kOpcodeDone);
    if (!p) ok = false;
    if (ok) p = vcs_script_put_imm32(p, end, static_cast<uint32_t>(slotId));
    if (!p) ok = false;
    if (ok) p = vcs_script_put_u16(p, end, kOpcodeTerminate);
    if (!p) ok = false;

    if (!ok) {
        InterlockedExchange(&slot->busy, 0);
        return luaL_error(state, "%s: failed to encode SCM command", info->name);
    }

    if (!vcs_script_queue_push(ip)) {
        InterlockedExchange(&slot->busy, 0);
        return luaL_error(state, "%s: SCM command queue is full", info->name);
    }

    const ULONGLONG start = GetTickCount64();
    while (InterlockedCompareExchange(&slot->busy, 0, 0) != 0) {
        if (GetTickCount64() - start > 5000) {
            // Keep the heap output buffer alive: the script may still complete later.
            outputValues.release();
            return luaL_error(state, "%s: SCM command timed out", info->name);
        }
        Sleep(1);
    }

    for (int i = 0, out = 0; i < argCount; ++i) {
        if (((info->outputMask >> i) & 1) == 0) continue;
        char type = i < typeCount ? types[i] : 'i';
        uint32_t bits = outputValues[static_cast<size_t>(out++)];
        PushOutputValue(state, bits, type);
    }
    return outputCount;
}

} // namespace moonloader
