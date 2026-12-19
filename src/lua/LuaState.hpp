#pragma once

#include <string>

struct lua_State;

namespace moonloader {

class LuaState {
public:
    LuaState();
    ~LuaState();

    LuaState(const LuaState&) = delete;
    LuaState& operator=(const LuaState&) = delete;

    bool Open();
    void Close();
    lua_State* Raw() const { return state_; }

    bool LoadFile(const std::string& path, std::string& error);
    bool PCall(int argumentCount, int resultCount, std::string& error);

    static int Traceback(lua_State* state);

private:
    lua_State* state_ = nullptr;
};

} // namespace moonloader
