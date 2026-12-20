#include "ScmBridge.hpp"

#include "lua/LuaScript.hpp"
#include "lua/LuaBinder.hpp"
#include "core/SafePatch.hpp"
#include "core/PerfStats.hpp"
#include "common.h"
#include "vcsplugin.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <windows.h>

#include <cctype>
#include <cmath>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace moonloader {

#include "ScmCommands.inc"
#include "ScmMetadata.inc"

namespace {

static_assert(VCS_SCRIPT_CALL_BASE == common::ScmOffsets::CallBase, "common.h CallBase mismatch");
static_assert(VCS_SCRIPT_CALL_SLOT_SIZE == common::ScmOffsets::CallSlotSize, "common.h CallSlotSize mismatch");
static_assert(VCS_SCRIPT_CALL_SLOTS == common::ScmOffsets::CallSlotCount, "common.h CallSlotCount mismatch");
static_assert(VCS_SCRIPT_SPACE_SIZE == common::ScmOffsets::ScriptSpaceSize, "common.h ScriptSpaceSize mismatch");
static_assert(VCS_SCRIPT_MAX_VARIABLES == common::ScmOffsets::MaxCallVariables, "common.h MaxCallVariables mismatch");

constexpr uint16_t kOpcodeSetup = common::ScmBytecode::OpcodeSetup;
constexpr uint16_t kOpcodeDone = common::ScmBytecode::OpcodeDone;
constexpr uint16_t kOpcodeTerminate = common::ScmBytecode::OpcodeTerminate;
constexpr uint8_t kTagImmediate = common::ScmBytecode::TagImmediate;
constexpr uint8_t kTagString = common::ScmBytecode::TagString;
constexpr uint8_t kLocalVarBase = common::ScmBytecode::LocalVarBase;
constexpr uint8_t kTagTerminator = common::ScmBytecode::TagTerminator;

const std::unordered_map<std::string, const ScmCommandInfo*>& CommandIndex()
{
    static const auto index = []() {
        std::unordered_map<std::string, const ScmCommandInfo*> map;
        map.reserve(g_scmCommandCount * 2);
        for (size_t i = 0; i < g_scmCommandCount; ++i) {
            const ScmCommandInfo& info = g_scmCommands[i];
            if (!info.name) continue;
            map.emplace(info.name, &info);
            std::string lower(info.name);
            for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            map.emplace(lower, &info);
        }
        return map;
    }();
    return index;
}

std::mutex g_orphanMutex;
struct OrphanOutput {
    VCSScriptCallSlot* slot = nullptr;
    std::unique_ptr<uint32_t[]> values;
};
std::vector<OrphanOutput> g_orphanOutputs;

void StoreOrphanOutput(VCSScriptCallSlot* slot, std::unique_ptr<uint32_t[]> values)
{
    if (!slot || !values) return;
    std::lock_guard<std::mutex> lock(g_orphanMutex);
    OrphanOutput orphan;
    orphan.slot = slot;
    orphan.values = std::move(values);
    g_orphanOutputs.push_back(std::move(orphan));
}

void CleanupOrphanOutputs()
{
    std::lock_guard<std::mutex> lock(g_orphanMutex);
    for (auto it = g_orphanOutputs.begin(); it != g_orphanOutputs.end();) {
        if (it->slot && InterlockedCompareExchange(&it->slot->busy, 0, 0) == 0) {
            it = g_orphanOutputs.erase(it);
        } else {
            ++it;
        }
    }
}

VCS_ProcessOneCommandFn g_originalProcessCmd = nullptr;
std::atomic<uint32_t> g_pendingMissionPassed{0};
std::atomic<bool> g_abortPending{false};
uint32_t g_slotDoneOffset[VCS_SCRIPT_CALL_SLOTS] = {};
volatile LONG g_slotFault[VCS_SCRIPT_CALL_SLOTS] = {};
volatile LONG g_slotFaultCode[VCS_SCRIPT_CALL_SLOTS] = {};
std::atomic<DWORD> g_scmThreadId{0};
const char* g_slotCommandName[VCS_SCRIPT_CALL_SLOTS] = {};

int __fastcall SafeProcessCommand(VCSScript* script)
{
    g_scmThreadId.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (!script || !g_originalProcessCmd) return -1;
    VCSScriptRuntime* rt = vcs_script_rt();
    uint32_t ip = script->current_ip;
    const uint32_t base = VCS_SCRIPT_CALL_BASE;
    const uint32_t limit = base + static_cast<uint32_t>(VCS_SCRIPT_CALL_SLOTS) * VCS_SCRIPT_CALL_SLOT_SIZE;
    if (rt && script) {
        uint8_t* space = vcs_script_space();
        uint32_t readIp = script->current_ip;
        if (space && vcs_memory_readable(reinterpret_cast<uintptr_t>(space) + readIp, 2)) {
            uint16_t opcode = 0;
            std::memcpy(&opcode, space + readIp, sizeof(opcode));
            if (opcode == 0x01eb || opcode == 0x036a || opcode == 0x022b) {
                g_pendingMissionPassed.fetch_add(1, std::memory_order_release);
            }
        }
    }
    if (rt && ip >= base && ip < limit) {
        int slot = static_cast<int>((ip - base) / VCS_SCRIPT_CALL_SLOT_SIZE);
        bool busy = InterlockedCompareExchange(&rt->call_slots[slot].busy, 0, 0) != 0;
        if (busy) {
            int result = 0;
            bool safe = SafePatch::Run([&]() { result = g_originalProcessCmd(script); });
            if (!safe) {
                LONG code = static_cast<LONG>(SafePatch::LastCode());
                InterlockedExchange(&g_slotFaultCode[slot], code);
                InterlockedExchange(&g_slotFault[slot], 1);
                script->current_ip = base + static_cast<uint32_t>(slot) * VCS_SCRIPT_CALL_SLOT_SIZE +
                                     g_slotDoneOffset[slot];
                std::string context = "SCM command ";
                context += (g_slotCommandName[slot] ? g_slotCommandName[slot] : "unknown");
                SafePatch::Report(context);
                return 0;
            }
            return result;
        }
    }
    return g_originalProcessCmd(script);
}

bool PutByte(uint8_t*& p, uint8_t* end, uint8_t v)
{
    if (p >= end) return false;
    *p++ = v;
    return true;
}

int AcquireCallSlot(VCSScriptRuntime* rt)
{
    CleanupOrphanOutputs();
    static volatile LONG cursor = 0;
    int start = (InterlockedIncrement(&cursor) - 1) % VCS_SCRIPT_CALL_SLOTS;
    if (start < 0) start = 0;
    for (int n = 0; n < VCS_SCRIPT_CALL_SLOTS; ++n) {
        int i = (start + n) % VCS_SCRIPT_CALL_SLOTS;
        if (InterlockedCompareExchange(&rt->call_slots[i].busy, 1, 0) == 0) return i;
    }
    return -1;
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

const char* ResolveScriptString(uint32_t offset)
{
    if (!offset || offset > 16u * 1024u * 1024u) return nullptr;
    uint8_t* space = vcs_script_space();
    if (!space) return nullptr;
    const char* text = reinterpret_cast<const char*>(space + offset);
    if (!vcs_memory_readable(reinterpret_cast<uintptr_t>(text), 1)) return nullptr;
    return text;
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
        const char* text = ResolveScriptString(bits);
        if (text) {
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

bool EncodeTaggedValue(lua_State* state, int index, uint8_t*& p, uint8_t* end)
{
    if (index < 0) index = lua_gettop(state) + index + 1;
    int type = lua_type(state, index);
    if (type == LUA_TTABLE) {
        lua_getfield(state, index, "__scm_type");
        const char* tagPtr = lua_tostring(state, -1);
        std::string tag = tagPtr ? tagPtr : "";
        lua_pop(state, 1);
        if (tag.empty()) return false;
        lua_getfield(state, index, "value");
        bool ok = true;
        if (tag == "int") {
            if (!lua_isnumber(state, -1)) {
                ok = false;
            } else {
                double d = lua_tonumber(state, -1);
                uint32_t bits = static_cast<uint32_t>(static_cast<int32_t>(d));
                p = vcs_script_put_imm32(p, end, bits);
                ok = p != nullptr;
            }
        } else if (tag == "float") {
            if (!lua_isnumber(state, -1)) {
                ok = false;
            } else {
                float f = static_cast<float>(lua_tonumber(state, -1));
                uint32_t bits = 0;
                std::memcpy(&bits, &f, sizeof(bits));
                p = vcs_script_put_imm32(p, end, bits);
                ok = p != nullptr;
            }
        } else if (tag == "string") {
            if (!lua_isstring(state, -1)) {
                ok = false;
            } else {
                size_t len = 0;
                const char* text = lua_tolstring(state, -1, &len);
                if (static_cast<size_t>(end - p) < len + 2) {
                    ok = false;
                } else {
                    *p++ = kTagString;
                    std::memcpy(p, text, len);
                    p += len;
                    *p++ = '\0';
                }
            }
        } else {
            ok = false;
        }
        lua_pop(state, 1);
        return ok;
    }
    if (type == LUA_TBOOLEAN) {
        p = vcs_script_put_imm32(p, end, lua_toboolean(state, index) ? 1u : 0u);
        return p != nullptr;
    }
    if (type == LUA_TNUMBER) {
        double d = lua_tonumber(state, index);
        double intPart = 0.0;
        if (std::isfinite(d) && std::modf(d, &intPart) == 0.0 &&
            intPart >= -2147483648.0 && intPart <= 2147483647.0) {
            uint32_t bits = static_cast<uint32_t>(static_cast<int32_t>(intPart));
            p = vcs_script_put_imm32(p, end, bits);
        } else {
            float f = static_cast<float>(d);
            uint32_t bits = 0;
            std::memcpy(&bits, &f, sizeof(bits));
            p = vcs_script_put_imm32(p, end, bits);
        }
        return p != nullptr;
    }
    if (type == LUA_TSTRING) {
        size_t len = 0;
        const char* text = lua_tolstring(state, index, &len);
        if (static_cast<size_t>(end - p) < len + 2) return false;
        *p++ = kTagString;
        std::memcpy(p, text, len);
        p += len;
        *p++ = '\0';
        return true;
    }
    return false;
}

void PushTrimmed(lua_State* state, const std::string& text)
{
    size_t a = 0, b = text.size();
    while (a < b && (text[a] == ' ' || text[a] == '\t')) ++a;
    while (b > a && (text[b - 1] == ' ' || text[b - 1] == '\t')) --b;
    lua_pushlstring(state, text.data() + a, b - a);
}

void PushNameTypeList(lua_State* state, const char* names, const char* types)
{
    lua_newtable(state);
    if (!names) return;
    std::string ns = names;
    std::string ts = types ? types : "";
    size_t npos = 0, tpos = 0;
    int index = 1;
    while (true) {
        size_t ncomma = ns.find(',', npos);
        size_t tcomma = ts.find(',', tpos);
        std::string name = ncomma == std::string::npos ? ns.substr(npos) : ns.substr(npos, ncomma - npos);
        std::string type = tcomma == std::string::npos ? ts.substr(tpos) : ts.substr(tpos, tcomma - tpos);
        if (name.empty() && type.empty()) break;
        lua_newtable(state);
        PushTrimmed(state, name);
        lua_setfield(state, -2, "name");
        PushTrimmed(state, type);
        lua_setfield(state, -2, "type");
        lua_rawseti(state, -2, index++);
        if (ncomma == std::string::npos) break;
        npos = ncomma + 1;
        tpos = tcomma == std::string::npos ? ts.size() : tcomma + 1;
    }
}

void PushCommandDescriptor(lua_State* state, const ScmCommandInfo* info)
{
    if (!info) { lua_pushnil(state); return; }
    lua_newtable(state);
    lua_pushstring(state, info->name ? info->name : "");
    lua_setfield(state, -2, "name");
    lua_pushinteger(state, info->opcode);
    lua_setfield(state, -2, "opcode");
    lua_pushstring(state, info->args ? info->args : "");
    lua_setfield(state, -2, "args");
    lua_pushstring(state, info->types ? info->types : "");
    lua_setfield(state, -2, "types");
    lua_pushinteger(state, info->outputMask);
    lua_setfield(state, -2, "outputMask");
    lua_pushboolean(state, info->condition ? 1 : 0);
    lua_setfield(state, -2, "condition");

    int inputs = 0, outputs = 0;
    bool variadic = false;
    const char* args = info->args ? info->args : "";
    for (size_t i = 0; args[i]; ++i) {
        if (args[i] == 'a') { variadic = true; break; }
        if ((info->outputMask >> i) & 1) ++outputs; else ++inputs;
    }
    lua_pushinteger(state, inputs);
    lua_setfield(state, -2, "inputCount");
    lua_pushinteger(state, outputs);
    lua_setfield(state, -2, "outputCount");
    lua_pushboolean(state, variadic ? 1 : 0);
    lua_setfield(state, -2, "variadic");

    ScmCommandMetadata meta{};
    ScmBridge::GetCommandMetadata(info->opcode, meta);
    lua_pushstring(state, meta.description ? meta.description : "");
    lua_setfield(state, -2, "description");
    lua_pushstring(state, meta.inputNames ? meta.inputNames : "");
    lua_setfield(state, -2, "inputNames");
    lua_pushstring(state, meta.inputTypes ? meta.inputTypes : "");
    lua_setfield(state, -2, "inputTypes");
    lua_pushstring(state, meta.outputNames ? meta.outputNames : "");
    lua_setfield(state, -2, "outputNames");
    lua_pushstring(state, meta.outputTypes ? meta.outputTypes : "");
    lua_setfield(state, -2, "outputTypes");
    PushNameTypeList(state, meta.inputNames, meta.inputTypes);
    lua_setfield(state, -2, "inputs");
    PushNameTypeList(state, meta.outputNames, meta.outputTypes);
    lua_setfield(state, -2, "outputs");
}

} // namespace

namespace {

bool InitializeRuntime(uintptr_t gameBase, bool& installedHook)
{
    using namespace common;
    installedHook = false;
    VCSScriptRuntime* rt = vcs_script_rt_attach();
    if (!rt) return false;
    if (rt->initialized == 1) return true;
    if (InterlockedCompareExchange((volatile LONG*)&rt->initialized, -1, 0) != 0) {
        while (rt->initialized == -1) Sleep(0);
        return rt->initialized == 1;
    }
    memset(rt, 0, sizeof(*rt));
    rt->base = gameBase;

    uintptr_t hit = 0;
    void* tramp = nullptr;
    if (!vcs_find_pattern_image(gameBase, ScmSignatures::Block, &hit)) goto fail;
    rt->scm_block_addr = vcs_resolve_rip32(
        hit + ScmOffsets::BlockLoadInstructionOffset,
        ScmOffsets::BlockLoadInstructionLength,
        ScmOffsets::BlockLoadDispOffset);
    if (!rt->scm_block_addr || !vcs_memory_readable(rt->scm_block_addr, 8)) goto fail;

    if (!vcs_find_pattern_image(gameBase, ScmSignatures::ProcessBody, &hit)) goto fail;
    rt->process_cmd_addr = vcs_find_function_start(gameBase, hit);
    if (!rt->process_cmd_addr) rt->process_cmd_addr = hit;

    if (!vcs_find_pattern_image(gameBase, ScmSignatures::CollectBody, &hit)) goto fail;
    rt->collect_params_addr = vcs_find_function_start(gameBase, hit);
    if (!rt->collect_params_addr) goto fail;

    if (!vcs_find_pattern_image(gameBase, ScmSignatures::GetVarBody, &hit)) goto fail;
    rt->get_var_ptr_addr = vcs_find_function_start(gameBase, hit);
    if (!rt->get_var_ptr_addr) goto fail;

    if (!vcs_find_pattern_image(gameBase, ScmSignatures::CompareBody, &hit)) goto fail;
    rt->update_compare_addr = vcs_find_function_start(gameBase, hit);
    if (!rt->update_compare_addr) goto fail;

    if (!vcs_find_pattern_image(gameBase, ScmSignatures::StartBody, &hit)) goto fail;
    rt->start_new_addr = vcs_find_function_start(gameBase, hit);
    if (!rt->start_new_addr) goto fail;

    rt->collect_params = (VCS_CollectParamsFn)rt->collect_params_addr;
    rt->get_var_ptr = (VCS_GetVarPtrFn)rt->get_var_ptr_addr;
    rt->update_compare = (VCS_UpdateCompareFlagFn)rt->update_compare_addr;
    rt->start_new = (VCS_StartNewScriptFn)rt->start_new_addr;

    if (!vcs_install_hook(gameBase, rt->process_cmd_addr, ScmSignatures::ProcessPrologue,
                          (void*)&vcs_script_hook_process_one, &tramp)) goto fail;
    rt->orig_process_cmd = (VCS_ProcessOneCommandFn)tramp;
    rt->initialized = 1;
    installedHook = true;
    return true;
fail:
    rt->initialized = 0;
    return false;
}

} // namespace

bool ScmBridge::Initialize(uintptr_t gameBase)
{
    bool installedHook = false;
    if (!InitializeRuntime(gameBase, installedHook)) return false;
    VCSScriptRuntime* rt = vcs_script_rt();
    if (rt && rt->orig_process_cmd && rt->orig_process_cmd != &SafeProcessCommand) {
        g_originalProcessCmd = rt->orig_process_cmd;
        rt->orig_process_cmd = &SafeProcessCommand;
    }
    return true;
}

bool ScmBridge::GetCommandMetadata(uint16_t opcode, ScmCommandMetadata& out)
{
    size_t lo = 0, hi = g_scmMetadataCount;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        uint16_t current = g_scmMetadata[mid].opcode;
        if (current == opcode) {
            out.description = g_scmMetadata[mid].description;
            out.inputNames = g_scmMetadata[mid].inputNames;
            out.inputTypes = g_scmMetadata[mid].inputTypes;
            out.outputNames = g_scmMetadata[mid].outputNames;
            out.outputTypes = g_scmMetadata[mid].outputTypes;
            return true;
        }
        if (current < opcode) lo = mid + 1;
        else hi = mid;
    }
    return false;
}

std::vector<const ScmCommandInfo*> ScmBridge::SearchCommands(const std::string& query, size_t limit)
{
    std::vector<const ScmCommandInfo*> result;
    std::string q;
    q.reserve(query.size());
    for (char c : query) q.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    if (limit == 0) limit = 50;
    if (limit > 200) limit = 200;
    for (size_t i = 0; i < g_scmCommandCount && result.size() < limit; ++i) {
        const ScmCommandInfo& info = g_scmCommands[i];
        if (!q.empty()) {
            std::string name = info.name ? info.name : "";
            for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            char opcode[16];
            std::snprintf(opcode, sizeof(opcode), "0x%04x", info.opcode);
            std::string args = info.args ? info.args : "";
            std::string types = info.types ? info.types : "";
            for (char& c : args) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            for (char& c : types) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (name.find(q) == std::string::npos && std::string(opcode).find(q) == std::string::npos &&
                args.find(q) == std::string::npos && types.find(q) == std::string::npos) continue;
        }
        result.push_back(&info);
    }
    return result;
}

const ScmCommandInfo* ScmBridge::FindCommand(const std::string& name)
{
    if (name.empty()) return nullptr;
    const auto& index = CommandIndex();
    auto it = index.find(name);
    if (it != index.end()) return it->second;
    std::string lower = name;
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    it = index.find(lower);
    return it != index.end() ? it->second : nullptr;
}

const ScmCommandInfo* ScmBridge::FindCommandByOpcode(uint16_t opcode)
{
    size_t lo = 0, hi = g_scmCommandCount;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        uint16_t current = g_scmCommands[mid].opcode;
        if (current == opcode) return &g_scmCommands[mid];
        if (current < opcode) lo = mid + 1;
        else hi = mid;
    }
    for (size_t i = 0; i < g_scmCommandCount; ++i) {
        if (g_scmCommands[i].opcode == opcode) return &g_scmCommands[i];
    }
    return nullptr;
}

const ScmCommandInfo* ScmBridge::CommandAt(size_t index)
{
    return index < g_scmCommandCount ? &g_scmCommands[index] : nullptr;
}

size_t ScmBridge::CommandCount()
{
    return g_scmCommandCount;
}

bool ScmBridge::IsSafePatchActive()
{
    VCSScriptRuntime* rt = vcs_script_rt();
    return rt && g_originalProcessCmd && rt->orig_process_cmd == &SafeProcessCommand;
}

bool ScmBridge::IsAvailable()
{
    return vcs_script_is_initialized() != 0;
}

uintptr_t ScmBridge::ScriptSpaceBase()
{
    return reinterpret_cast<uintptr_t>(vcs_script_space());
}

uint32_t ScmBridge::ConsumeMissionPassed()
{
    return g_pendingMissionPassed.exchange(0, std::memory_order_acq_rel);
}

void ScmBridge::AbortPendingOnQuit()
{
    g_abortPending.store(true, std::memory_order_release);
}

uint32_t ScmBridge::ScriptSpaceSize()
{
    return vcs_script_space_size();
}

bool ScmBridge::ScriptString(uint32_t offset, std::string& out)
{
    out.clear();
    if (!offset) return false;
    const char* text = ResolveScriptString(offset);
    if (!text) return false;
    out = text;
    return true;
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

    lua_pushcfunction(state, &ScmBridge::LuaMakeInt);
    lua_setfield(state, scmTable, "int");
    lua_pushcfunction(state, &ScmBridge::LuaMakeFloat);
    lua_setfield(state, scmTable, "float");
    lua_pushcfunction(state, &ScmBridge::LuaScriptSpace);
    lua_setfield(state, scmTable, "script_space");
    lua_pushcfunction(state, &ScmBridge::LuaFindCommands);
    lua_setfield(state, scmTable, "find");
    lua_pushcfunction(state, &ScmBridge::LuaDescribeCommand);
    lua_setfield(state, scmTable, "describe");
    lua_pushcfunction(state, &ScmBridge::LuaInvokeCommand);
    lua_setfield(state, scmTable, "invoke");
    lua_pushinteger(state, static_cast<lua_Integer>(g_scmCommandCount));
    lua_setfield(state, scmTable, "count");

    // Convenience table for commands whose names collide with Lua/core globals (print, wait, ...).
    lua_setglobal(state, "scm");
    // Safe wrappers for every SCM command: scm.safe.name(...) -> true, outputs... | false, err
    static const char* kSafeScmLua =
        "do\n"
        "  local scm = scm\n"
        "  local safe = {}\n"
        "  local skip = { int = true, float = true, script_space = true, find = true, describe = true, invoke = true }\n"
        "  local unpack = unpack or table.unpack\n"
        "  local function pack(...) return { n = select('#', ...), ... } end\n"
        "  for name, fn in pairs(scm) do\n"
        "    if type(fn) == 'function' and not skip[name] then\n"
        "      safe[name] = function(...)\n"
        "        local r = pack(pcall(fn, ...))\n"
        "        if r[1] then return true, unpack(r, 2, r.n) end\n"
        "        return false, r[2]\n"
        "      end\n"
        "    end\n"
        "  end\n"
        "  scm.safe = safe\n"
        "  scm.invokeSafe = function(name, ...)\n"
        "    local fn = scm[name]\n"
        "    if type(fn) ~= 'function' then return false, 'unknown SCM command: ' .. tostring(name) end\n"
        "    local r = pack(pcall(fn, ...))\n"
        "    if r[1] then return true, unpack(r, 2, r.n) end\n"
        "    return false, r[2]\n"
        "  end\n"
        "end\n";
    luaL_dostring(state, kSafeScmLua);
    (void)script;
}

int ScmBridge::LuaMakeInt(lua_State* state)
{
    lua_newtable(state);
    lua_pushnumber(state, luaL_checknumber(state, 1));
    lua_setfield(state, -2, "value");
    lua_pushliteral(state, "int");
    lua_setfield(state, -2, "__scm_type");
    return 1;
}

int ScmBridge::LuaMakeFloat(lua_State* state)
{
    lua_newtable(state);
    lua_pushnumber(state, luaL_checknumber(state, 1));
    lua_setfield(state, -2, "value");
    lua_pushliteral(state, "float");
    lua_setfield(state, -2, "__scm_type");
    return 1;
}

int ScmBridge::LuaScriptSpace(lua_State* state)
{
    uint8_t* space = vcs_script_space();
    if (!space) {
        lua_pushnil(state);
        return 1;
    }
    lua_pushnumber(state, static_cast<lua_Number>(reinterpret_cast<uintptr_t>(space)));
    lua_pushnumber(state, static_cast<lua_Number>(vcs_script_space_size()));
    return 2;
}

int ScmBridge::LuaFindCommands(lua_State* state)
{
    const char* query = luaL_optstring(state, 1, "");
    size_t limit = static_cast<size_t>(luaL_optinteger(state, 2, 50));
    if (limit == 0) limit = 50;
    auto results = SearchCommands(query ? query : "", limit);
    lua_newtable(state);
    for (size_t i = 0; i < results.size(); ++i) {
        PushCommandDescriptor(state, results[i]);
        lua_rawseti(state, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

int ScmBridge::LuaDescribeCommand(lua_State* state)
{
    const ScmCommandInfo* info = nullptr;
    if (lua_isnumber(state, 1)) {
        info = FindCommandByOpcode(static_cast<uint16_t>(lua_tointeger(state, 1)));
    } else if (lua_isstring(state, 1)) {
        info = FindCommand(lua_tostring(state, 1));
    } else if (lua_istable(state, 1)) {
        lua_getfield(state, 1, "name");
        if (lua_isstring(state, -1)) info = FindCommand(lua_tostring(state, -1));
        lua_pop(state, 1);
    }
    if (!info) {
        if (lua_isnumber(state, 1)) {
            lua_pushnil(state);
            lua_pushfstring(state, "unknown SCM opcode: %d", static_cast<int>(lua_tointeger(state, 1)));
        } else {
            const char* displayName = "?";
            if (lua_isstring(state, 1)) displayName = lua_tostring(state, 1);
            else if (lua_istable(state, 1)) {
                lua_getfield(state, 1, "name");
                if (lua_isstring(state, -1)) displayName = lua_tostring(state, -1);
                lua_pop(state, 1);
            }
            lua_pushnil(state);
            lua_pushfstring(state, "unknown SCM command: %s", displayName);
        }
        return 2;
    }
    PushCommandDescriptor(state, info);
    return 1;
}

int ScmBridge::LuaInvokeCommand(lua_State* state)
{
    const char* name = luaL_checkstring(state, 1);
    const ScmCommandInfo* info = FindCommand(name);
    if (!info) {
        lua_pushnil(state);
        lua_pushfstring(state, "unknown SCM command: %s", name);
        return 2;
    }
    int argumentCount = lua_gettop(state) - 1;
    lua_pushlightuserdata(state, const_cast<ScmCommandInfo*>(info));
    lua_pushcclosure(state, &ScmBridge::LuaDispatch, 1);
    lua_remove(state, 1);
    lua_insert(state, 1);
    if (lua_pcall(state, argumentCount, LUA_MULTRET, 0) != 0) {
        return lua_error(state);
    }
    return lua_gettop(state);
}

int ScmBridge::LuaDispatch(lua_State* state)
{
    ScopedPerfTimer perfTimer(PerfStats::Instance().scmInvoke);
    const auto* info = static_cast<const ScmCommandInfo*>(lua_touserdata(state, lua_upvalueindex(1)));
    if (!info) return luaL_error(state, "invalid SCM command descriptor");

    const char* args = info->args;
    const char* types = info->types;
    int argCount = static_cast<int>(std::strlen(args));
    int typeCount = static_cast<int>(std::strlen(types));
    const char* variadic = std::strchr(args, 'a');
    bool isVariadic = variadic != nullptr;

    int outputCount = 0;
    for (int i = 0; i < argCount; ++i) {
        if ((info->outputMask >> i) & 1) ++outputCount;
    }
    int inputCount = InputCount(*info);
    int fixedInputs = inputCount;
    if (isVariadic) {
        fixedInputs = 0;
        for (int i = 0; i < argCount && args[i] != 'a'; ++i) {
            if (((info->outputMask >> i) & 1) == 0) ++fixedInputs;
        }
    }
    int provided = lua_gettop(state);
    if (isVariadic) {
        if (provided < fixedInputs) {
            return luaL_error(state, "%s expects at least %d argument(s) (%s), got %d",
                              info->name, fixedInputs, args, provided);
        }
    } else if (provided != inputCount) {
        return luaL_error(state, "%s expects %d argument(s) (%s), got %d",
                          info->name, inputCount, args, provided);
    }

    VCSScriptRuntime* rt = vcs_script_rt();
    if (!rt || rt->initialized != 1 || !rt->start_new || !rt->scm_block_addr) {
        return luaL_error(state, "%s: SCM script runtime is not initialized", info->name);
    }
    DWORD scmThread = g_scmThreadId.load(std::memory_order_relaxed);
    if (scmThread != 0 && GetCurrentThreadId() == scmThread) {
        return luaL_error(state, "%s: cannot be called from the game/render thread (e.g. inside imgui.on_draw); poll in main()/lua_thread and cache the result", info->name);
    }

    int slotId = AcquireCallSlot(rt);
    if (slotId < 0) {
        return luaL_error(state, "%s: no free SCM call slots", info->name);
    }

    VCSScriptCallSlot* slot = &rt->call_slots[slotId];
    slot->var_count = 0;
    std::memset(slot->vars, 0, sizeof(slot->vars));
    std::memset(slot->out_ptrs, 0, sizeof(slot->out_ptrs));
    g_slotCommandName[slotId] = info->name;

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
    std::string encodeError;
    p = vcs_script_put_u16(p, end, kOpcodeSetup);
    if (!p) ok = false;
    if (ok) p = vcs_script_put_imm32(p, end, static_cast<uint32_t>(slotId));
    if (!p) ok = false;
    if (ok) p = vcs_script_put_u16(p, end, info->opcode);
    if (!p) ok = false;

    int inputIndex = 1;
    int outputIndex = 0;
    if (isVariadic && (info->opcode == common::ScmBytecode::OpcodeCallNot ||
                       info->opcode == common::ScmBytecode::OpcodeCall)) {
        // CALL_NOT / CALL encoding: byte args, byte out, byte locals_base_index, label, args...
        int extra = provided - 4;
        if (!lua_isnumber(state, 1) || !lua_isnumber(state, 2) ||
            !lua_isnumber(state, 3) || !lua_isnumber(state, 4)) {
            ok = false;
            encodeError = "expected numeric args, out, locals_base_index and label";
        } else {
            int argCountParam = static_cast<int>(lua_tonumber(state, 1));
            int outParam = static_cast<int>(lua_tonumber(state, 2));
            int localsBase = static_cast<int>(lua_tonumber(state, 3));
            if (argCountParam != extra) {
                ok = false;
                encodeError = "args count must equal the number of trailing arguments (got " +
                              std::to_string(argCountParam) + ", expected " + std::to_string(extra) + ")";
            } else if (argCountParam < 0 || argCountParam > 255 ||
                       outParam < 0 || outParam > 255 ||
                       localsBase < 0 || localsBase > 255) {
                ok = false;
                encodeError = "args, out and locals_base_index must be in range 0..255";
            } else {
                if (!PutByte(p, end, static_cast<uint8_t>(argCountParam))) ok = false;
                if (ok && !PutByte(p, end, static_cast<uint8_t>(outParam))) ok = false;
                if (ok && !PutByte(p, end, static_cast<uint8_t>(localsBase))) ok = false;
                if (ok) {
                    int32_t label = static_cast<int32_t>(lua_tonumber(state, 4));
                    p = vcs_script_put_imm32(p, end, static_cast<uint32_t>(label));
                    if (!p) ok = false;
                }
                for (int i = 5; ok && i <= provided; ++i) {
                    if (!EncodeTaggedValue(state, i, p, end)) {
                        ok = false;
                        encodeError = "unsupported argument #" + std::to_string(i - 4) +
                                      " (use number, boolean, string, scm.int() or scm.float())";
                    }
                }
            }
        }
    } else if (isVariadic && info->opcode == common::ScmBytecode::OpcodeStartNewScript) {
        // START_NEW_SCRIPT encoding: label, tagged args..., 0x00 terminator
        if (provided - 1 > 96) {
            ok = false;
            encodeError = "start_new_script accepts at most 96 trailing arguments";
        } else if (!lua_isnumber(state, 1)) {
            ok = false;
            encodeError = "label must be a number";
        } else {
            int32_t label = static_cast<int32_t>(lua_tonumber(state, 1));
            p = vcs_script_put_imm32(p, end, static_cast<uint32_t>(label));
            if (!p) ok = false;
            for (int i = 2; ok && i <= provided; ++i) {
                if (!EncodeTaggedValue(state, i, p, end)) {
                    ok = false;
                    encodeError = "unsupported argument #" + std::to_string(i - 1) +
                                  " (use number, boolean, string, scm.int() or scm.float())";
                }
            }
            if (ok && !PutByte(p, end, kTagTerminator)) ok = false;
        }
    } else if (isVariadic) {
        ok = false;
    } else {
        for (int i = 0; ok && i < argCount; ++i) {
            char arg = args[i];
            char type = i < typeCount ? types[i] : 'i';
            bool isOutput = ((info->outputMask >> i) & 1) != 0;
            if (isOutput) {
                if (slot->var_count >= VCS_SCRIPT_MAX_VARIABLES) { ok = false; break; }
                int var = slot->var_count++;
                slot->vars[var] = 0;
                slot->out_ptrs[var] = &outputValues[static_cast<size_t>(outputIndex++)];
                if (!PutByte(p, end, static_cast<uint8_t>(kLocalVarBase + var))) ok = false;
            } else if (arg == 'v') {
                uint32_t bits = ReadIntegerBits(state, inputIndex++, type);
                p = vcs_script_put_imm32(p, end, bits);
                if (!p) ok = false;
            } else if (arg == 'i') {
                int luaIndex = inputIndex++;
                if (info->opcode == 0x013c && i == 3) {
                    double ev = luaL_checknumber(state, luaIndex);
                    if (!std::isfinite(ev) || ev < 3.0 || ev > 11.0) ev = 4.0;
                    uint32_t bits = static_cast<uint32_t>(static_cast<int32_t>(ev));
                    p = vcs_script_put_imm32(p, end, bits);
                } else {
                    uint32_t bits = ReadIntegerBits(state, luaIndex, type);
                    p = vcs_script_put_imm32(p, end, bits);
                }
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
                *p++ = kTagString;
                std::memcpy(p, text, len);
                p += len;
                *p++ = '\0';
            } else {
                ok = false;
                break;
            }
        }
    }

    uint32_t conditionResult = 0;
    if (info->condition && ok) {
        if (slot->var_count >= VCS_SCRIPT_MAX_VARIABLES) {
            ok = false;
            encodeError = "too many variables for condition command";
        } else {
            int resultVar = slot->var_count++;
            slot->vars[resultVar] = 0;
            slot->out_ptrs[resultVar] = &conditionResult;
            uint32_t condEnd = ip + static_cast<uint32_t>(p - (space + ip));
            uint32_t falseLabel = condEnd + common::ScmBytecode::ConditionFalseLabelDelta;
            uint32_t endLabel = condEnd + common::ScmBytecode::ConditionEndLabelDelta;
            auto emitOp = [&](uint16_t opcode) {
                if (ok) { p = vcs_script_put_u16(p, end, opcode); if (!p) ok = false; }
            };
            auto emitImm = [&](uint32_t value) {
                if (ok) { p = vcs_script_put_imm32(p, end, value); if (!p) ok = false; }
            };
            // goto_if_false falseLabel
            emitOp(common::ScmBytecode::OpcodeGotoIfFalse);
            emitImm(falseLabel);
            // set_var_int resultVar, 1
            emitOp(common::ScmBytecode::OpcodeSetVarInt);
            if (ok && !PutByte(p, end, static_cast<uint8_t>(kLocalVarBase + resultVar))) ok = false;
            emitImm(1);
            // goto endLabel
            emitOp(common::ScmBytecode::OpcodeGoto);
            emitImm(endLabel);
            // falseLabel: set_var_int resultVar, 0
            emitOp(common::ScmBytecode::OpcodeSetVarInt);
            if (ok && !PutByte(p, end, static_cast<uint8_t>(kLocalVarBase + resultVar))) ok = false;
            emitImm(0);
        }
    }

    if (ok) {
        g_slotDoneOffset[slotId] = static_cast<uint32_t>(p - (space + ip));
        InterlockedExchange(&g_slotFault[slotId], 0);
        InterlockedExchange(&g_slotFaultCode[slotId], 0);
    }
    if (ok) p = vcs_script_put_u16(p, end, kOpcodeDone);
    if (!p) ok = false;
    if (ok) p = vcs_script_put_imm32(p, end, static_cast<uint32_t>(slotId));
    if (!p) ok = false;
    if (ok) p = vcs_script_put_u16(p, end, kOpcodeTerminate);
    if (!p) ok = false;

    if (!ok) {
        InterlockedExchange(&slot->busy, 0);
        if (!encodeError.empty()) {
            return luaL_error(state, "%s: %s", info->name, encodeError.c_str());
        }
        return luaL_error(state, "%s: failed to encode SCM command", info->name);
    }

    if (!vcs_script_queue_push(ip)) {
        InterlockedExchange(&slot->busy, 0);
        return luaL_error(state, "%s: SCM command queue is full", info->name);
    }

    const ULONGLONG start = GetTickCount64();
    while (InterlockedCompareExchange(&slot->busy, 0, 0) != 0) {
        if (g_abortPending.load(std::memory_order_acquire)) {
            StoreOrphanOutput(slot, std::move(outputValues));
            return luaL_error(state, "%s: aborted during game quit", info->name);
        }
        if (GetTickCount64() - start > 5000) {
            // Keep the output buffer alive until the game finishes the queued command.
            StoreOrphanOutput(slot, std::move(outputValues));
            return luaL_error(state, "%s: SCM command timed out", info->name);
        }
        Sleep(1);
    }
    if (InterlockedCompareExchange(&g_slotFault[slotId], 0, 0) != 0) {
        DWORD code = static_cast<DWORD>(InterlockedCompareExchange(&g_slotFaultCode[slotId], 0, 0));
        char hex[32];
        std::snprintf(hex, sizeof(hex), "0x%08lX", static_cast<unsigned long>(code));
        StoreOrphanOutput(slot, std::move(outputValues));
        return luaL_error(state, "%s: native exception %s caught by SAFE_PATCH", info->name, hex);
    }

    int returned = 0;
    for (int i = 0, out = 0; i < argCount; ++i) {
        if (((info->outputMask >> i) & 1) == 0) continue;
        char type = i < typeCount ? types[i] : 'i';
        uint32_t bits = outputValues[static_cast<size_t>(out++)];
        PushOutputValue(state, bits, type);
        ++returned;
    }
    if (info->condition) {
        lua_pushboolean(state, conditionResult ? 1 : 0);
        ++returned;
    }
    return returned;
}


bool ScmBridge::Invoke(const char* name, const std::vector<ScmInput>& inputs,
                       std::vector<uint32_t>& outputs, std::string* error,
                       uint32_t timeoutMs, bool* conditionResult)
{
    ScopedPerfTimer perfTimer(PerfStats::Instance().scmInvoke);
    outputs.clear();
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!name || !*name) return fail("empty SCM command name");
    const ScmCommandInfo* info = FindCommand(name);
    if (!info) return fail(std::string("unknown SCM command: ") + name);
    if (std::strchr(info->args, 'a')) return fail(std::string(name) + ": variable-length SCM commands are not supported by Invoke");

    int argCount = static_cast<int>(std::strlen(info->args));
    int typeCount = static_cast<int>(std::strlen(info->types));
    int inputCount = InputCount(*info);
    if (static_cast<int>(inputs.size()) != inputCount) {
        return fail(std::string(name) + ": expected " + std::to_string(inputCount) +
                    " input(s), got " + std::to_string(inputs.size()));
    }
    int outputCount = 0;
    for (int i = 0; i < argCount; ++i) if ((info->outputMask >> i) & 1) ++outputCount;

    DWORD scmThread = g_scmThreadId.load(std::memory_order_relaxed);
    if (scmThread != 0 && GetCurrentThreadId() == scmThread) {
        return fail(std::string(name) +
                    ": cannot be called from the game/render thread (e.g. inside imgui.on_draw); "
                    "poll in main()/lua_thread and cache the result");
    }
    VCSScriptRuntime* rt = vcs_script_rt();
    if (!rt || rt->initialized != 1 || !rt->start_new || !rt->scm_block_addr) {
        return fail(std::string(name) + ": SCM script runtime is not initialized");
    }
    uint8_t* space = vcs_script_space();
    if (!space) return fail(std::string(name) + ": script space is unavailable");

    int slotId = AcquireCallSlot(rt);
    if (slotId < 0) return fail(std::string(name) + ": no free SCM call slots");
    VCSScriptCallSlot* slot = &rt->call_slots[slotId];
    slot->var_count = 0;
    std::memset(slot->vars, 0, sizeof(slot->vars));
    std::memset(slot->out_ptrs, 0, sizeof(slot->out_ptrs));
    g_slotCommandName[slotId] = info->name;

    uint32_t ip = VCS_SCRIPT_CALL_BASE + static_cast<uint32_t>(slotId) * VCS_SCRIPT_CALL_SLOT_SIZE;
    if (ip + VCS_SCRIPT_CALL_SLOT_SIZE > vcs_script_space_size()) {
        InterlockedExchange(&slot->busy, 0);
        return fail(std::string(name) + ": script call slot is out of range");
    }

    std::unique_ptr<uint32_t[]> outputValues;
    if (outputCount > 0) outputValues.reset(new uint32_t[static_cast<size_t>(outputCount)]());
    uint8_t* p = space + ip;
    uint8_t* end = p + VCS_SCRIPT_CALL_SLOT_SIZE;
    bool ok = true;
    p = vcs_script_put_u16(p, end, kOpcodeSetup);
    if (!p) ok = false;
    if (ok) p = vcs_script_put_imm32(p, end, static_cast<uint32_t>(slotId));
    if (!p) ok = false;
    if (ok) p = vcs_script_put_u16(p, end, info->opcode);
    if (!p) ok = false;

    int inputIndex = 0;
    int outputIndex = 0;
    auto encodeString = [&](const std::string& text) -> bool {
        if (static_cast<size_t>(end - p) < text.size() + 2) return false;
        *p++ = kTagString;
        std::memcpy(p, text.data(), text.size());
        p += text.size();
        *p++ = '\0';
        return true;
    };
    for (int i = 0; ok && i < argCount; ++i) {
        char arg = info->args[i];
        char type = i < typeCount ? info->types[i] : 'i';
        bool isOutput = ((info->outputMask >> i) & 1) != 0;
        if (isOutput) {
            if (slot->var_count >= VCS_SCRIPT_MAX_VARIABLES) { ok = false; break; }
            int var = slot->var_count++;
            slot->vars[var] = 0;
            slot->out_ptrs[var] = &outputValues[static_cast<size_t>(outputIndex++)];
            if (!PutByte(p, end, static_cast<uint8_t>(kLocalVarBase + var))) ok = false;
            continue;
        }
        const ScmInput& input = inputs[static_cast<size_t>(inputIndex++)];
        if (arg == 'v') {
            uint32_t bits = 0;
            if (type == 'f' || input.kind == ScmInput::Kind::Floating) {
                float f = input.kind == ScmInput::Kind::Floating
                    ? static_cast<float>(input.floatValue)
                    : static_cast<float>(input.intValue);
                std::memcpy(&bits, &f, sizeof(bits));
            } else {
                bits = static_cast<uint32_t>(input.kind == ScmInput::Kind::Integer
                    ? input.intValue : static_cast<int64_t>(input.floatValue));
            }
            p = vcs_script_put_imm32(p, end, bits);
            if (!p) ok = false;
        } else if (arg == 'i') {
            int64_t value = input.kind == ScmInput::Kind::Floating
                ? static_cast<int64_t>(input.floatValue)
                : (input.kind == ScmInput::Kind::Integer ? input.intValue : 0);
            p = vcs_script_put_imm32(p, end, static_cast<uint32_t>(value));
            if (!p) ok = false;
        } else if (arg == 'f') {
            float f = input.kind == ScmInput::Kind::Floating
                ? static_cast<float>(input.floatValue)
                : static_cast<float>(input.intValue);
            uint32_t bits = 0;
            std::memcpy(&bits, &f, sizeof(bits));
            p = vcs_script_put_imm32(p, end, bits);
            if (!p) ok = false;
        } else if (arg == 's') {
            if (input.kind == ScmInput::Kind::Text) ok = encodeString(input.stringValue);
            else ok = encodeString(std::to_string(input.intValue));
        } else {
            ok = false;
        }
    }

    uint32_t conditionBits = 0;
    if (info->condition && ok) {
        if (slot->var_count >= VCS_SCRIPT_MAX_VARIABLES) {
            ok = false;
        } else {
            int resultVar = slot->var_count++;
            slot->vars[resultVar] = 0;
            slot->out_ptrs[resultVar] = &conditionBits;
            uint32_t condEnd = ip + static_cast<uint32_t>(p - (space + ip));
            uint32_t falseLabel = condEnd + common::ScmBytecode::ConditionFalseLabelDelta;
            uint32_t endLabel = condEnd + common::ScmBytecode::ConditionEndLabelDelta;
            auto emitOp = [&](uint16_t opcode) {
                if (ok) { p = vcs_script_put_u16(p, end, opcode); if (!p) ok = false; }
            };
            auto emitImm = [&](uint32_t value) {
                if (ok) { p = vcs_script_put_imm32(p, end, value); if (!p) ok = false; }
            };
            emitOp(common::ScmBytecode::OpcodeGotoIfFalse); emitImm(falseLabel);
            emitOp(common::ScmBytecode::OpcodeSetVarInt);
            if (ok && !PutByte(p, end, static_cast<uint8_t>(kLocalVarBase + resultVar))) ok = false;
            emitImm(1);
            emitOp(common::ScmBytecode::OpcodeGoto); emitImm(endLabel);
            emitOp(common::ScmBytecode::OpcodeSetVarInt);
            if (ok && !PutByte(p, end, static_cast<uint8_t>(kLocalVarBase + resultVar))) ok = false;
            emitImm(0);
        }
    }

    if (ok) {
        g_slotDoneOffset[slotId] = static_cast<uint32_t>(p - (space + ip));
        InterlockedExchange(&g_slotFault[slotId], 0);
        InterlockedExchange(&g_slotFaultCode[slotId], 0);
    }
    if (ok) p = vcs_script_put_u16(p, end, kOpcodeDone);
    if (!p) ok = false;
    if (ok) p = vcs_script_put_imm32(p, end, static_cast<uint32_t>(slotId));
    if (!p) ok = false;
    if (ok) p = vcs_script_put_u16(p, end, kOpcodeTerminate);
    if (!p) ok = false;
    if (!ok) {
        InterlockedExchange(&slot->busy, 0);
        return fail(std::string(name) + ": failed to encode SCM command");
    }
    if (!vcs_script_queue_push(ip)) {
        InterlockedExchange(&slot->busy, 0);
        return fail(std::string(name) + ": SCM command queue is full");
    }
    const ULONGLONG start = GetTickCount64();
    while (InterlockedCompareExchange(&slot->busy, 0, 0) != 0) {
        if (g_abortPending.load(std::memory_order_acquire)) {
            StoreOrphanOutput(slot, std::move(outputValues));
            return fail(std::string(name) + ": aborted during game quit");
        }
        if (GetTickCount64() - start > timeoutMs) {
            StoreOrphanOutput(slot, std::move(outputValues));
            return fail(std::string(name) + ": SCM command timed out");
        }
        Sleep(1);
    }
    if (InterlockedCompareExchange(&g_slotFault[slotId], 0, 0) != 0) {
        DWORD code = static_cast<DWORD>(InterlockedCompareExchange(&g_slotFaultCode[slotId], 0, 0));
        char hex[32];
        std::snprintf(hex, sizeof(hex), "0x%08lX", static_cast<unsigned long>(code));
        return fail(std::string(name) + ": native exception " + hex + " caught by SAFE_PATCH");
    }
    if (outputCount > 0) {
        outputs.assign(outputValues.get(), outputValues.get() + outputCount);
    }
    if (conditionResult) *conditionResult = conditionBits != 0;
    return true;
}


bool ScmBridge::InvokeCameraFixed(float x, float y, float z,
                                  float tx, float ty, float tz,
                                  int switchStyle, std::string* error)
{
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    VCSScriptRuntime* rt = vcs_script_rt();
    if (!rt || rt->initialized != 1 || !rt->start_new || !rt->scm_block_addr) {
        return fail("SCM runtime not initialized");
    }
    if (!vcs_script_space()) return fail("script space unavailable");
    int slotId = AcquireCallSlot(rt);
    if (slotId < 0) return fail("no free SCM call slots");
    VCSScriptCallSlot* slot = &rt->call_slots[slotId];
    slot->var_count = 0;
    std::memset(slot->vars, 0, sizeof(slot->vars));
    std::memset(slot->out_ptrs, 0, sizeof(slot->out_ptrs));
    g_slotCommandName[slotId] = "camera_fixed";

    uint32_t ip = VCS_SCRIPT_CALL_BASE + static_cast<uint32_t>(slotId) * VCS_SCRIPT_CALL_SLOT_SIZE;
    if (ip + VCS_SCRIPT_CALL_SLOT_SIZE > vcs_script_space_size()) {
        InterlockedExchange(&slot->busy, 0);
        return fail("camera call slot out of range");
    }
    uint8_t* space = vcs_script_space();
    uint8_t* p = space + ip;
    uint8_t* end = p + VCS_SCRIPT_CALL_SLOT_SIZE;
    bool ok = true;
    auto putOp = [&](uint16_t op) {
        if (ok) { p = vcs_script_put_u16(p, end, op); if (!p) ok = false; }
    };
    auto putU32 = [&](uint32_t v) {
        if (ok) { p = vcs_script_put_imm32(p, end, v); if (!p) ok = false; }
    };
    auto putF = [&](float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof(bits));
        putU32(bits);
    };

    putOp(kOpcodeSetup);
    putU32(static_cast<uint32_t>(slotId));
    // 0x00B9 set_fixed_camera_position x,y,z,xRot,yRot,zRot
    putOp(0x00b9);
    putF(x); putF(y); putF(z); putF(0.0f); putF(0.0f); putF(0.0f);
    // 0x00BA point_camera_at_point x,y,z,switchStyle
    putOp(0x00ba);
    putF(tx); putF(ty); putF(tz); putU32(static_cast<uint32_t>(switchStyle));
    if (ok) {
        g_slotDoneOffset[slotId] = static_cast<uint32_t>(p - (space + ip));
        InterlockedExchange(&g_slotFault[slotId], 0);
        InterlockedExchange(&g_slotFaultCode[slotId], 0);
    }
    putOp(kOpcodeDone);
    putU32(static_cast<uint32_t>(slotId));
    putOp(kOpcodeTerminate);
    if (!ok) {
        InterlockedExchange(&slot->busy, 0);
        return fail("failed to encode camera script");
    }
    if (!vcs_script_queue_push(ip)) {
        InterlockedExchange(&slot->busy, 0);
        return fail("SCM queue full");
    }
    const ULONGLONG start = GetTickCount64();
    while (InterlockedCompareExchange(&slot->busy, 0, 0) != 0) {
        if (g_abortPending.load(std::memory_order_acquire)) return fail("camera command aborted during game quit");
        if (GetTickCount64() - start > 1000) return fail("camera command timed out");
        Sleep(1);
    }
    if (InterlockedCompareExchange(&g_slotFault[slotId], 0, 0) != 0) {
        DWORD code = static_cast<DWORD>(InterlockedCompareExchange(&g_slotFaultCode[slotId], 0, 0));
        char hex[32];
        std::snprintf(hex, sizeof(hex), "0x%08lX", static_cast<unsigned long>(code));
        return fail(std::string("camera native exception ") + hex);
    }
    return true;
}

} // namespace moonloader
