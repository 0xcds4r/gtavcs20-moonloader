#pragma once

#include "console/CodeEditor.hpp"
#include "core/FileSystem.hpp"
#include "core/GamePaths.hpp"
#include "core/Logger.hpp"
#include "game/GameMemory.hpp"
#include "lua/LuaState.hpp"

#include <windows.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct ImGuiInputTextCallbackData;
struct lua_State;

namespace moonloader {

class Console;
class LuaScript;
class AiBridge;
class ScriptEngine;

enum class ConsoleLevel {
    Input,
    Output,
    Info,
    Success,
    Warning,
    Error,
    Debug
};

struct ConsoleEntry {
    uint64_t seq = 0;
    ConsoleLevel level = ConsoleLevel::Output;
    std::string timestamp;
    std::string text;
};

struct ConsoleCommandInfo {
    std::string name;
    std::string usage;
    std::string description;
    std::string category;
    std::vector<std::string> aliases;
    std::function<void(Console&, const std::vector<std::string>&)> handler;
};

struct ConsoleFileEntry {
    std::string fullPath;
    std::string relativePath;
    uint64_t size = 0;
    uint64_t modified = 0;
};

class Console {
public:
    using Args = std::vector<std::string>;
    using Handler = std::function<void(Console&, const Args&)>;

    Console(Logger& logger, ScriptEngine& engine, const GamePaths& paths, GameMemory& game);
    ~Console();

    Console(const Console&) = delete;
    Console& operator=(const Console&) = delete;

    void Initialize();
    void Shutdown();
    void Render();
    void RenderDisabled();
    void PollToggleKey();

    void RegisterCommand(const std::string& name, const std::string& usage,
                         const std::string& description, const std::string& category,
                         Handler handler, std::vector<std::string> aliases = {});
    const ConsoleCommandInfo* FindCommand(const std::string& name) const;
    const std::vector<ConsoleCommandInfo>& Commands() const { return commands_; }
    bool Execute(const std::string& line);
    std::string ExecuteAndCapture(const std::string& line, bool& ok);

    void Print(const std::string& text, ConsoleLevel level = ConsoleLevel::Output);
    void AppendExternal(const std::string& text, ConsoleLevel level = ConsoleLevel::Output);
    void Clear();

    void Open();
    void Close();
    void Toggle();
    void RequestCloseConsole();
    bool IsOpen() const { return open_; }
    bool HasDirtyEditors() const;
    void SelectTab(int tab);
    void OpenEditor(const std::string& pathOrQuery);
    bool SaveEditor(bool reloadScript, bool silent = false);

    bool EvalLua(const std::string& code);
    std::string EvalLuaAndCapture(const std::string& code, bool& ok);
    lua_State* LuaStateHandle() const;
    ConsoleLevel ParseLevel(const std::string& level) const;

    const std::string& RawLine() const { return lastRawLine_; }
    void RefreshFileList() { filesDirty_ = true; RefreshFiles(); }

    void SetAiBridge(AiBridge* bridge) { ai_ = bridge; }
    ScriptEngine& Engine() { return engine_; }
    Logger& Log() { return logger_; }
    const GamePaths& Paths() const { return paths_; }
    GameMemory& Game() { return game_; }

private:
    static int InputCallback(ImGuiInputTextCallbackData* data);
    static int LuaPrintCallback(lua_State* state);

    void RenderWindow();
    void RenderConsoleTab();
    void RenderScriptsTab();
    void RenderEditorTab();
    void RenderLiveEditTab();
    void RenderNewScriptModal();
    void RenderStatusBar();
    void RefreshFiles();
    void SubmitInput();
    void HistoryStep(int direction, ImGuiInputTextCallbackData* data);
    void CompleteInput(ImGuiInputTextCallbackData* data);
    std::vector<std::string> BuildCompletions(const std::string& prefix, bool commandToken,
                                              const std::string& commandName);
    std::string ResolveScriptPath(const std::string& input) const;
    bool MatchesFilter(const std::string& text, const std::string& filter) const;
    LuaScript* FindScriptByQuery(const std::string& query) const;
    bool OpenEditorInternal(const std::string& fullPath);
    CodeEditor* ActiveEditor();
    const CodeEditor* ActiveEditor() const;
    bool SaveEditorObject(CodeEditor& editor, bool reloadScript, bool silent);
    void SaveAllDrafts();
    void CloseEditorTab(int index);
    void RequestCloseEditorTab(int index);
    void RequestReloadFromDisk(int index);
    void RequestDeleteFile(const std::string& fullPath);
    void DeleteScriptFile(const std::string& fullPath);
    void DoReloadFromDisk(int index);
    void RenderFindBar(CodeEditor& editor);
    void RenderEditorDiagnostics(CodeEditor& editor);
    void RenderGotoModal();
    void RenderConfirmModal();
    std::string DraftPathFor(const std::string& fullPath) const;
    std::string RelativePathFor(const std::string& fullPath) const;

    Logger& logger_;
    ScriptEngine& engine_;
    const GamePaths& paths_;
    GameMemory& game_;

    std::unique_ptr<LuaState> luaState_;

    bool open_ = false;
    bool prevF1Down_ = false;
    int consoleFilter_ = 0;
    bool inputActive_ = false;
    bool fullscreen_ = false;
    int activeTab_ = 0;
    int previousTab_ = -1;
    int tabRequest_ = -1;
    bool focusInput_ = false;
    bool scrollToBottom_ = false;
    char commandInput_[2048] = {};

    mutable CRITICAL_SECTION logLock_;
    mutable CRITICAL_SECTION stateLock_;
    bool renderDisabled_ = false;
    std::deque<ConsoleEntry> entries_;
    uint64_t nextSeq_ = 1;
    static constexpr size_t kMaxEntries = 5000;

    std::vector<std::string> history_;
    size_t historyIndex_ = 0;
    std::string historyDraft_;
    std::vector<std::string> completionCandidates_;
    int completionIndex_ = -1;
    std::string completionToken_;
    size_t completionTokenStart_ = 0;

    std::vector<ConsoleCommandInfo> commands_;
    std::unordered_map<std::string, size_t> commandIndex_;

    uint32_t selectedScriptId_ = 0;
    char scriptFilter_[128] = {};
    char fileFilter_[128] = {};
    std::vector<ConsoleFileEntry> files_;
    bool filesDirty_ = true;
    std::string selectedFile_;
    bool newScriptModal_ = false;
    char newScriptName_[256] = {};

    std::vector<std::unique_ptr<CodeEditor>> editors_;
    int activeEditor_ = -1;
    int editorTabRequest_ = -1;
    std::string draftsDir_;
    uint64_t lastDraftSaveTick_ = 0;

    bool findVisible_ = false;
    bool replaceVisible_ = false;
    bool findFocus_ = false;
    bool findCaseSensitive_ = false;
    char findInput_[256] = {};
    char replaceInput_[256] = {};
    std::string findStatus_;

    bool gotoModalRequested_ = false;
    bool gotoFocus_ = false;
    char gotoInput_[32] = {};

    enum class ConfirmAction { None, CloseConsole, CloseEditorTab, ReloadFromDisk, DeleteScript };
    ConfirmAction confirmAction_ = ConfirmAction::None;
    int confirmEditorIndex_ = -1;
    std::string confirmFilePath_;
    bool confirmPopupRequested_ = false;

    std::string lastRawLine_;
    AiBridge* ai_ = nullptr;
    uint64_t bridgeUrlCopiedAt_ = 0;
    char livePrompt_[512] = {};

    float lastFps_ = 0.0f;
};

} // namespace moonloader
