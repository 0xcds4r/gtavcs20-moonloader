#pragma once

#include <windows.h>

#include <functional>
#include <string>

namespace moonloader {

class Logger {
public:
    Logger();
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void Initialize(const std::string& path);
    void Info(const std::string& message);
    void Warning(const std::string& message);
    void Error(const std::string& message);
    void ScriptPrint(const std::string& scriptName, const std::string& message);
    void Raw(const std::string& line);
    using Sink = std::function<void(const std::string& level, const std::string& message)>;
    void SetSink(Sink sink);

private:
    void Write(const std::string& level, const std::string& message);
    void AppendLocked(const std::string& line);
    static std::string Timestamp();

    std::string path_;
    Sink sink_;
    CRITICAL_SECTION lock_;
};

} // namespace moonloader
