#include "SafePatch.hpp"

#include "core/Logger.hpp"

#include <cstdio>

namespace moonloader {

thread_local SafePatchFrame* g_safePatchCurrent = nullptr;
thread_local DWORD g_safePatchLastCode = 0;
thread_local uintptr_t g_safePatchLastAddress = 0;
thread_local unsigned g_safePatchLastCount = 0;

namespace {

PVOID g_vehHandle = nullptr;
Logger* g_safePatchLogger = nullptr;

bool IsRecoverableException(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_INT_OVERFLOW:
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
    case EXCEPTION_FLT_INVALID_OPERATION:
    case EXCEPTION_FLT_OVERFLOW:
    case EXCEPTION_FLT_UNDERFLOW:
    case EXCEPTION_DATATYPE_MISALIGNMENT:
    case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        return true;
    default:
        return false;
    }
}

LONG CALLBACK SafePatchExceptionHandler(PEXCEPTION_POINTERS info)
{
    if (!info || !info->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    SafePatchFrame* frame = g_safePatchCurrent;
    if (!frame) return EXCEPTION_CONTINUE_SEARCH;
    DWORD code = info->ExceptionRecord->ExceptionCode;
    if (!IsRecoverableException(code)) return EXCEPTION_CONTINUE_SEARCH;
    g_safePatchLastCode = code;
    g_safePatchLastAddress = reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress);
    ++g_safePatchLastCount;
    longjmp(frame->env, 1);
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

bool SafePatch::Initialize()
{
    if (g_vehHandle) return true;
    g_vehHandle = AddVectoredExceptionHandler(1, &SafePatchExceptionHandler);
    return g_vehHandle != nullptr;
}

void SafePatch::Shutdown()
{
    if (g_vehHandle) {
        RemoveVectoredExceptionHandler(g_vehHandle);
        g_vehHandle = nullptr;
    }
}

void SafePatch::SetLogger(Logger* logger)
{
    g_safePatchLogger = logger;
}

bool SafePatch::IsActive()
{
    return g_safePatchCurrent != nullptr;
}

DWORD SafePatch::LastCode()
{
    return g_safePatchLastCode;
}

uintptr_t SafePatch::LastAddress()
{
    return g_safePatchLastAddress;
}

unsigned SafePatch::LastCount()
{
    return g_safePatchLastCount;
}

void SafePatch::ResetStats()
{
    g_safePatchLastCode = 0;
    g_safePatchLastAddress = 0;
    g_safePatchLastCount = 0;
}

void SafePatch::Report(const std::string& context)
{
    if (!g_safePatchLogger) return;
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer),
                  "SAFE_PATCH: prevented crash (%s), exception 0x%08lX at 0x%llX",
                  context.c_str(), static_cast<unsigned long>(g_safePatchLastCode),
                  static_cast<unsigned long long>(g_safePatchLastAddress));
    g_safePatchLogger->Error(buffer);
}

} // namespace moonloader
