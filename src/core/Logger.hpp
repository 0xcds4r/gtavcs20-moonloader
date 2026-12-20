#pragma once

#include <windows.h>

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

private:
    void Write(const std::string& level, const std::string& message);
    void AppendLocked(const std::string& line);
    static std::string Timestamp();

    std::string path_;
    CRITICAL_SECTION lock_;
};

} // namespace moonloader
