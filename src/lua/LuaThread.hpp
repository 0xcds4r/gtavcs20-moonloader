#pragma once

#include <cstdint>
#include <string>

struct lua_State;

namespace moonloader {

class LuaScript;

class LuaThread {
public:
    LuaThread(LuaScript& script, lua_State* state, int registryRef, bool mainThread,
              std::string name = {}, int initialArguments = 0);
    ~LuaThread();

    LuaThread(const LuaThread&) = delete;
    LuaThread& operator=(const LuaThread&) = delete;

    uint64_t Id() const { return id_; }
    lua_State* State() const { return state_; }
    bool IsMain() const { return mainThread_; }
    bool IsFinished() const { return finished_; }
    bool IsParked() const { return wakeTick_ == kForever; }
    uint64_t WakeTick() const { return wakeTick_; }
    const std::string& Name() const { return name_; }

    void RequestWait(int milliseconds);
    void Unpark();
    void Resume();
    void Terminate();

private:
    static constexpr uint64_t kForever = ~static_cast<uint64_t>(0);

    LuaScript& script_;
    uint64_t id_ = 0;
    lua_State* state_ = nullptr;
    int registryRef_ = -1;
    bool mainThread_ = false;
    bool finished_ = false;
    uint64_t wakeTick_ = 0;
    int pendingArguments_ = 0;
    std::string name_;
};

} // namespace moonloader
