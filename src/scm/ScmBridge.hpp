#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct lua_State;

namespace moonloader {

class LuaScript;

struct ScmCommandMetadata {
    const char* description = nullptr;
    const char* inputNames = nullptr;
    const char* inputTypes = nullptr;
    const char* outputNames = nullptr;
    const char* outputTypes = nullptr;
};

struct ScmCommandInfo {
    uint16_t opcode;
    uint16_t outputMask;
    const char* name;
    const char* args;
    const char* types;
    bool condition;
};

struct ScmInput {
    enum class Kind { Integer, Floating, Text };
    Kind kind = Kind::Integer;
    int64_t intValue = 0;
    double floatValue = 0.0;
    std::string stringValue;

    static ScmInput MakeInt(int64_t value)
    {
        ScmInput input;
        input.kind = Kind::Integer;
        input.intValue = value;
        return input;
    }
    static ScmInput MakeFloat(double value)
    {
        ScmInput input;
        input.kind = Kind::Floating;
        input.floatValue = value;
        return input;
    }
    static ScmInput MakeString(const std::string& value)
    {
        ScmInput input;
        input.kind = Kind::Text;
        input.stringValue = value;
        return input;
    }
};

class ScmBridge {
public:
    static bool Initialize(uintptr_t gameBase);
    static bool IsAvailable();
    static uint32_t ConsumeMissionPassed();
    static void AbortPendingOnQuit();
    static bool IsSafePatchActive();
    static std::vector<const ScmCommandInfo*> SearchCommands(const std::string& query, size_t limit = 50);
    static const ScmCommandInfo* FindCommand(const std::string& name);
    static const ScmCommandInfo* FindCommandByOpcode(uint16_t opcode);
    static const ScmCommandInfo* CommandAt(size_t index);
    static size_t CommandCount();
    static bool GetCommandMetadata(uint16_t opcode, ScmCommandMetadata& out);
    static uintptr_t ScriptSpaceBase();
    static uint32_t ScriptSpaceSize();
    static bool ScriptString(uint32_t offset, std::string& out);
    static void BindLua(lua_State* state, LuaScript& script);
    static int LuaDispatch(lua_State* state);
    static int LuaMakeInt(lua_State* state);
    static int LuaMakeFloat(lua_State* state);
    static int LuaScriptSpace(lua_State* state);
    static int LuaFindCommands(lua_State* state);
    static int LuaDescribeCommand(lua_State* state);
    static int LuaInvokeCommand(lua_State* state);

    static bool Invoke(const char* name, const std::vector<ScmInput>& inputs,
                       std::vector<uint32_t>& outputs, std::string* error = nullptr,
                       uint32_t timeoutMs = 5000, bool* conditionResult = nullptr);
    static bool InvokeCameraFixed(float x, float y, float z,
                                  float tx, float ty, float tz,
                                  int switchStyle, std::string* error = nullptr);

private:
    static int InputCount(const ScmCommandInfo& info);
};

} // namespace moonloader
