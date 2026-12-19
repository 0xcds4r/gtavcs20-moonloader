#include "Logger.hpp"

#include <windows.h>

#include <cstdio>

namespace moonloader {

namespace {

class LockGuard {
public:
    explicit LockGuard(CRITICAL_SECTION& section) : section_(section)
    {
        EnterCriticalSection(&section_);
    }
    ~LockGuard()
    {
        LeaveCriticalSection(&section_);
    }
    LockGuard(const LockGuard&) = delete;
    LockGuard& operator=(const LockGuard&) = delete;
private:
    CRITICAL_SECTION& section_;
};

} // namespace

Logger::Logger()
{
    InitializeCriticalSection(&lock_);
}

Logger::~Logger()
{
    DeleteCriticalSection(&lock_);
}

void Logger::Initialize(const std::string& path)
{
    LockGuard lock(lock_);
    path_ = path;
}

void Logger::Info(const std::string& message)
{
    Write("INFO", message);
}

void Logger::Warning(const std::string& message)
{
    Write("WARN", message);
}

void Logger::Error(const std::string& message)
{
    Write("ERROR", message);
}

void Logger::ScriptPrint(const std::string& scriptName, const std::string& message)
{
    std::string line = "[" + Timestamp() + "] [" + scriptName + "] " + message + "\r\n";
    LockGuard lock(lock_);
    if (path_.empty()) return;
    HANDLE h = CreateFileA(path_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    SetFilePointer(h, 0, nullptr, FILE_END);
    DWORD written = 0;
    WriteFile(h, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(h);
}

void Logger::Raw(const std::string& line)
{
    LockGuard lock(lock_);
    if (path_.empty()) return;
    std::string data = line + "\r\n";
    HANDLE h = CreateFileA(path_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    SetFilePointer(h, 0, nullptr, FILE_END);
    DWORD written = 0;
    WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(h);
}

void Logger::Write(const std::string& level, const std::string& message)
{
    std::string line = "[" + Timestamp() + "] [" + level + "] " + message + "\r\n";
    LockGuard lock(lock_);
    if (path_.empty()) return;
    HANDLE h = CreateFileA(path_.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    SetFilePointer(h, 0, nullptr, FILE_END);
    DWORD written = 0;
    WriteFile(h, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(h);
}

std::string Logger::Timestamp()
{
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u %02u:%02u:%02u.%03u",
                  static_cast<unsigned>(st.wYear), static_cast<unsigned>(st.wMonth),
                  static_cast<unsigned>(st.wDay), static_cast<unsigned>(st.wHour),
                  static_cast<unsigned>(st.wMinute), static_cast<unsigned>(st.wSecond),
                  static_cast<unsigned>(st.wMilliseconds));
    return buf;
}

} // namespace moonloader
