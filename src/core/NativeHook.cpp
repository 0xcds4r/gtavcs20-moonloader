#include "NativeHook.hpp"

#include "core/SafePatch.hpp"
#include "lua/LuaScript.hpp"
#include "lua/LuaState.hpp"
#include "lua/ScriptEngine.hpp"

#include "MinHook.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <windows.h>

#include <array>
#include <cmath>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace moonloader {

namespace {

constexpr int kMaxHooks = 64;
constexpr int kMaxArgs = 6;

using OriginalFn = uint64_t (__fastcall*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

struct HookEntry {
    int id = 0;
    int slot = 0;
    uint32_t scriptId = 0;
    LuaScript* script = nullptr;
    lua_State* state = nullptr;
    int callbackRef = LUA_NOREF;
    void* target = nullptr;
    void* detour = nullptr;
    void* original = nullptr;
    bool active = false;
    bool enabled = true;
    uint64_t calls = 0;
    uint64_t skipped = 0;
    uint64_t errors = 0;
};

std::recursive_mutex g_hookMutex;
std::array<std::shared_ptr<HookEntry>, kMaxHooks> g_slots;
bool g_initialized = false;

std::shared_ptr<HookEntry> FindEntry(int id)
{
    if (id <= 0) return nullptr;
    std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
    for (const auto& entry : g_slots) {
        if (entry && entry->id == id) return entry;
    }
    return nullptr;
}

uint64_t CallOriginalRaw(const HookEntry& entry, uint64_t a, uint64_t b, uint64_t c,
                         uint64_t d, uint64_t e, uint64_t f)
{
    if (!entry.original) return 0;
    auto fn = reinterpret_cast<OriginalFn>(entry.original);
    uint64_t result = 0;
    bool ok = SafePatch::Run([&]() { result = fn(a, b, c, d, e, f); });
    if (!ok) {
        SafePatch::Report("memory hook original");
    }
    return result;
}

uint64_t ReadArg(lua_State* state, int index)
{
    if (lua_isnoneornil(state, index)) return 0;
    if (lua_isboolean(state, index)) return lua_toboolean(state, index) ? 1 : 0;
    double value = luaL_checknumber(state, index);
    if (!std::isfinite(value)) return 0;
    return static_cast<uint64_t>(static_cast<int64_t>(value));
}

void PushArg(lua_State* state, uint64_t value)
{
    lua_pushnumber(state, static_cast<lua_Number>(value));
}

int LuaHookOriginal(lua_State* state)
{
    auto* entry = static_cast<HookEntry*>(lua_touserdata(state, lua_upvalueindex(1)));
    if (!entry || !entry->original) {
        lua_pushnumber(state, 0);
        return 1;
    }
    uint64_t args[kMaxArgs] = {};
    int provided = lua_gettop(state);
    for (int i = 0; i < kMaxArgs && i < provided; ++i)
        args[i] = ReadArg(state, i + 1);
    uint64_t result = CallOriginalRaw(*entry, args[0], args[1], args[2], args[3], args[4], args[5]);
    lua_pushnumber(state, static_cast<lua_Number>(result));
    return 1;
}

uint64_t DispatchInternal(int slot, uint64_t a, uint64_t b, uint64_t c,
                          uint64_t d, uint64_t e, uint64_t f)
{
    std::shared_ptr<HookEntry> entry;
    {
        std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
        if (slot >= 0 && slot < kMaxHooks) entry = g_slots[slot];
    }
    if (!entry || !entry->active || !entry->enabled) {
        if (entry && entry->original) return CallOriginalRaw(*entry, a, b, c, d, e, f);
        return 0;
    }
    entry->calls++;

    LuaScript* script = entry->script;
    lua_State* state = entry->state;
    if (!script || !state || entry->callbackRef == LUA_NOREF) {
        return CallOriginalRaw(*entry, a, b, c, d, e, f);
    }

    ScriptEngine& engine = script->Engine();
    if (!engine.TryLockLua()) {
        entry->skipped++;
        return CallOriginalRaw(*entry, a, b, c, d, e, f);
    }

    uint64_t result = 0;
    bool runOriginal = true;
    bool skipOriginal = false;
    int top = lua_gettop(state);
    bool safe = SafePatch::Run([&]() {
        lua_rawgeti(state, LUA_REGISTRYINDEX, entry->callbackRef);
        if (!lua_isfunction(state, -1)) {
            lua_settop(state, top);
            return;
        }
        lua_pushlightuserdata(state, entry.get());
        lua_pushcclosure(state, &LuaHookOriginal, 1);
        PushArg(state, a); PushArg(state, b); PushArg(state, c);
        PushArg(state, d); PushArg(state, e); PushArg(state, f);
        int status = lua_pcall(state, 7, 1, 0);
        if (status != 0) {
            const char* message = lua_tostring(state, -1);
            entry->errors++;
            if (script->Engine().GetConsole()) {
                // Keep logging lightweight; Logger is accessed below.
            }
            engine.Log().Error("memory hook [" + script->Filename() + "]: " +
                               (message ? message : "lua error"));
            lua_settop(state, top);
            return;
        }
        if (lua_isnumber(state, -1)) {
            double value = lua_tonumber(state, -1);
            result = std::isfinite(value)
                ? static_cast<uint64_t>(static_cast<int64_t>(value))
                : 0;
            runOriginal = false;
            skipOriginal = false;
        } else if (lua_isboolean(state, -1)) {
            result = lua_toboolean(state, -1) ? 1 : 0;
            runOriginal = false;
        } else {
            runOriginal = true;
        }
        lua_settop(state, top);
    });

    engine.UnlockLua();

    if (!safe) {
        entry->errors++;
        SafePatch::Report("memory hook callback [" + script->Filename() + "]");
        lua_settop(state, top);
        return CallOriginalRaw(*entry, a, b, c, d, e, f);
    }
    if (runOriginal && !skipOriginal) {
        result = CallOriginalRaw(*entry, a, b, c, d, e, f);
    }
    return result;
}

template <std::size_t N>
uint64_t HookThunk(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f)
{
    return DispatchInternal(static_cast<int>(N), a, b, c, d, e, f);
}

template <std::size_t... I>
void* ThunkForSlot(int slot, std::index_sequence<I...>)
{
    static void* const table[] = { reinterpret_cast<void*>(&HookThunk<I>)... };
    if (slot < 0 || slot >= static_cast<int>(sizeof...(I))) return nullptr;
    return table[slot];
}

void* GetThunk(int slot)
{
    return ThunkForSlot(slot, std::make_index_sequence<kMaxHooks>{});
}

} // namespace

uint64_t NativeHook::Dispatch(int slot, uint64_t a, uint64_t b, uint64_t c,
                              uint64_t d, uint64_t e, uint64_t f)
{
    return DispatchInternal(slot, a, b, c, d, e, f);
}

bool NativeHook::Add(uintptr_t target, LuaScript* script, int callbackRef, int& outId, std::string& error)
{
    if (!target || !script || callbackRef == LUA_NOREF) {
        error = "invalid hook arguments";
        return false;
    }
    std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
    if (!g_initialized) {
        MH_STATUS status = MH_Initialize();
        if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
            error = std::string("MinHook init failed: ") + MH_StatusToString(status);
            return false;
        }
        g_initialized = true;
    }
    for (const auto& existing : g_slots) {
        if (existing && existing->active && existing->target == reinterpret_cast<void*>(target)) {
            error = "address is already hooked";
            return false;
        }
    }
    int slot = -1;
    for (int i = 0; i < kMaxHooks; ++i) {
        if (!g_slots[static_cast<size_t>(i)]) { slot = i; break; }
    }
    if (slot < 0) {
        error = "too many hooks (max 64)";
        return false;
    }
    void* detour = GetThunk(slot);
    if (!detour) {
        error = "failed to resolve detour thunk";
        return false;
    }
    auto entry = std::make_shared<HookEntry>();
    entry->id = slot + 1;
    entry->slot = slot;
    entry->scriptId = script->Id();
    entry->script = script;
    entry->state = script->State();
    entry->callbackRef = callbackRef;
    entry->target = reinterpret_cast<void*>(target);
    entry->detour = detour;
    entry->active = true;

    MH_STATUS status = MH_CreateHook(entry->target, detour, &entry->original);
    if (status != MH_OK) {
        error = std::string("MH_CreateHook failed: ") + MH_StatusToString(status);
        return false;
    }
    status = MH_EnableHook(entry->target);
    if (status != MH_OK) {
        MH_RemoveHook(entry->target);
        error = std::string("MH_EnableHook failed: ") + MH_StatusToString(status);
        return false;
    }
    g_slots[static_cast<size_t>(slot)] = entry;
    outId = entry->id;
    return true;
}

bool NativeHook::Remove(int id)
{
    std::shared_ptr<HookEntry> entry;
    {
        std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
        entry = FindEntry(id);
        if (!entry) return false;
        if (entry->active) {
            MH_DisableHook(entry->target);
            MH_RemoveHook(entry->target);
            entry->active = false;
        }
        g_slots[static_cast<size_t>(entry->slot)].reset();
    }
    if (entry->state && entry->callbackRef != LUA_NOREF) {
        luaL_unref(entry->state, LUA_REGISTRYINDEX, entry->callbackRef);
        entry->callbackRef = LUA_NOREF;
    }
    return true;
}

void NativeHook::RemoveForScript(uint32_t scriptId)
{
    for (int i = 0; i < kMaxHooks; ++i) {
        int id = 0;
        {
            std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
            if (g_slots[static_cast<size_t>(i)] && g_slots[static_cast<size_t>(i)]->scriptId == scriptId)
                id = g_slots[static_cast<size_t>(i)]->id;
        }
        if (id > 0) Remove(id);
    }
}

bool NativeHook::SetEnabled(int id, bool enabled)
{
    std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
    auto entry = FindEntry(id);
    if (!entry || !entry->active) return false;
    MH_STATUS status = enabled ? MH_EnableHook(entry->target) : MH_DisableHook(entry->target);
    if (status == MH_OK || status == MH_ERROR_ENABLED || status == MH_ERROR_DISABLED) {
        entry->enabled = enabled;
        return true;
    }
    return false;
}

bool NativeHook::Exists(int id)
{
    return FindEntry(id) != nullptr;
}

bool NativeHook::GetStats(int id, HookStats& out)
{
    std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
    auto entry = FindEntry(id);
    if (!entry) return false;
    out.calls = entry->calls;
    out.skipped = entry->skipped;
    out.errors = entry->errors;
    out.enabled = entry->enabled;
    out.active = entry->active;
    out.target = reinterpret_cast<uintptr_t>(entry->target);
    return true;
}

uint64_t NativeHook::CallOriginal(int id, const uint64_t* args, int count)
{
    std::shared_ptr<HookEntry> entry;
    {
        std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
        entry = FindEntry(id);
    }
    if (!entry || !entry->original) return 0;
    uint64_t a[kMaxArgs] = {};
    for (int i = 0; i < kMaxArgs && i < count; ++i) a[i] = args[i];
    return CallOriginalRaw(*entry, a[0], a[1], a[2], a[3], a[4], a[5]);
}

int NativeHook::Count()
{
    std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
    int count = 0;
    for (const auto& entry : g_slots) if (entry && entry->active) ++count;
    return count;
}

void NativeHook::Shutdown()
{
    std::lock_guard<std::recursive_mutex> lock(g_hookMutex);
    for (auto& entry : g_slots) {
        if (entry && entry->active) {
            MH_DisableHook(entry->target);
            MH_RemoveHook(entry->target);
            entry->active = false;
        }
        entry.reset();
    }
    if (g_initialized) {
        MH_Uninitialize();
        g_initialized = false;
    }
}

}
