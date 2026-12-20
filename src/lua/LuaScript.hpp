#pragma once

#include "IScript.hpp"
#include "LuaState.hpp"
#include "ScriptEngine.hpp"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct lua_State;

namespace moonloader {

class LuaThread;

class LuaScript final : public IScript {
public:
    LuaScript(ScriptEngine& engine, uint32_t id, std::string path);
    ~LuaScript() override;

    LuaScript(const LuaScript&) = delete;
    LuaScript& operator=(const LuaScript&) = delete;

    bool Load() override;
    void Update(uint64_t now) override;
    void Shutdown(bool quitGame) override;
    uint32_t Id() const override { return id_; }
    const std::string& Name() const override { return name_; }
    bool IsFinished() const override { return finished_; }

    ScriptEngine& Engine() { return engine_; }
    lua_State* State() const { return state_.Raw(); }
    const std::string& Path() const { return path_; }
    const std::string& Filename() const { return filename_; }
    const ScriptMetadata& Metadata() const { return metadata_; }
    ScriptMetadata& MutableMetadata() { return metadata_; }
    void SetDisplayName(const std::string& name) { metadata_.name = name; name_ = name; }

    void Pause() { paused_ = true; }
    void Resume() { paused_ = false; }
    bool IsPaused() const { return paused_; }
    void RequestUnload() { unloadRequested_ = true; }
    void RequestReload();
    bool IsReloadRequested() const { return reloadRequested_; }
    void ClearReloadRequest() { reloadRequested_ = false; }

    void AddEventHandler(const std::string& eventName, lua_State* callerState, int functionIndex);
    int RemoveEventHandler(const std::string& eventName, lua_State* callerState, int functionIndex);
    int ReferenceFunction(lua_State* callerState, int functionIndex);
    void DispatchEvent(const std::string& eventName,
                       const std::function<void(lua_State*)>& pushArguments,
                       int argumentCount);
    bool HasEventBinding() const;
    void AddImGuiCallback(lua_State* callerState, int functionIndex);
    void ClearImGuiCallbacks();
    void RenderImGui();

    LuaThread* SpawnThread(lua_State* callerState, int argumentCount);
    LuaThread* FindThreadById(uint64_t id) const;
    void NotifyThreadFinished(LuaThread& thread);

private:
    bool HasGlobalFunction(const char* name) const;
    void CreateMainThread();
    void Finish(bool quitGame);

    ScriptEngine& engine_;
    uint32_t id_ = 0;
    std::string path_;
    std::string filename_;
    std::string name_;
    ScriptMetadata metadata_;
    LuaState state_;
    std::vector<std::unique_ptr<LuaThread>> threads_;
    std::unordered_map<std::string, std::vector<int>> eventHandlers_;
    std::vector<int> imguiCallbacks_;
    bool loaded_ = false;
    bool finished_ = false;
    bool paused_ = false;
    bool unloadRequested_ = false;
    bool reloadRequested_ = false;
    bool mainFinished_ = false;
};

} // namespace moonloader
