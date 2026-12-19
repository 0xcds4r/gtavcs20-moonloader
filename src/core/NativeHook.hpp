#pragma once

#include <cstdint>
#include <string>

struct lua_State;

namespace moonloader {

class LuaScript;

struct HookStats {
    uint64_t calls = 0;
    uint64_t skipped = 0;
    uint64_t errors = 0;
    bool enabled = false;
    bool active = false;
    uintptr_t target = 0;
};

class NativeHook {
public:
    static bool Add(uintptr_t target, LuaScript* script, int callbackRef, int& outId, std::string& error);
    static bool Remove(int id);
    static void RemoveForScript(uint32_t scriptId);
    static bool SetEnabled(int id, bool enabled);
    static bool Exists(int id);
    static bool GetStats(int id, HookStats& out);
    static uint64_t CallOriginal(int id, const uint64_t* args, int count);
    static uint64_t Dispatch(int slot, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f);
    static void Shutdown();
    static int Count();
};

}
