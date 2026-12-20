#include <winsock2.h>
#include <ws2tcpip.h>

#include "AiBridge.hpp"

#include "common.h"
#include "core/FileSystem.hpp"
#include "core/SafePatch.hpp"
#include "core/Security.hpp"
#include "lua/LuaScript.hpp"
#include "scm/ScmBridge.hpp"

extern "C" {
#include "lua.h"
}

#include <d3d9.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <sstream>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../third_party/stb/stb_image_write.h"
#pragma GCC diagnostic pop

namespace moonloader {

namespace {

constexpr uint16_t kDefaultPort = 38765;
constexpr size_t kMaxBodySize = 4 * 1024 * 1024;

class LuaLockGuard {
public:
    explicit LuaLockGuard(ScriptEngine& engine) : engine_(engine) { engine_.LockLua(); }
    ~LuaLockGuard() { engine_.UnlockLua(); }
    LuaLockGuard(const LuaLockGuard&) = delete;
    LuaLockGuard& operator=(const LuaLockGuard&) = delete;
private:
    ScriptEngine& engine_;
};

std::string Lower(std::string value)
{
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

std::string Trim(const std::string& value)
{
    size_t start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    size_t end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

std::string JsonEscape(const std::string& value)
{
    std::string out;
    out.reserve(value.size() + 8);
    for (unsigned char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

std::string JsonString(const std::string& value)
{
    return "\"" + JsonEscape(value) + "\"";
}

bool SendAll(SOCKET socket, const char* data, size_t size)
{
    size_t sent = 0;
    while (sent < size) {
        int chunk = send(socket, data + sent, static_cast<int>(std::min<size_t>(size - sent, 1 << 20)), 0);
        if (chunk <= 0) return false;
        sent += static_cast<size_t>(chunk);
    }
    return true;
}

void SendResponse(SOCKET socket, int code, const char* reason, const std::string& contentType,
                  const void* body, size_t size)
{
    char header[512];
    int length = std::snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "Cache-Control: no-store\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "\r\n",
        code, reason, contentType.c_str(), size);
    if (length <= 0) return;
    SendAll(socket, header, static_cast<size_t>(length));
    if (size && body) SendAll(socket, static_cast<const char*>(body), size);
}

void SendJson(SOCKET socket, int code, const char* reason, const std::string& json)
{
    SendResponse(socket, code, reason, "application/json; charset=utf-8", json.data(), json.size());
}

void SendText(SOCKET socket, int code, const char* reason, const std::string& text)
{
    SendResponse(socket, code, reason, "text/plain; charset=utf-8", text.data(), text.size());
}

void SendError(SOCKET socket, int code, const char* reason, const std::string& message)
{
    SendJson(socket, code, reason, std::string("{\"ok\":false,\"error\":") + JsonString(message) + "}");
}

std::string UrlDecode(const std::string& value, bool plusAsSpace)
{
    std::string out;
    out.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        char c = value[i];
        if (c == '+' && plusAsSpace) {
            out.push_back(' ');
        } else if (c == '%' && i + 2 < value.size() &&
                   std::isxdigit(static_cast<unsigned char>(value[i + 1])) &&
                   std::isxdigit(static_cast<unsigned char>(value[i + 2]))) {
            auto hex = [](char h) {
                if (h >= '0' && h <= '9') return h - '0';
                if (h >= 'a' && h <= 'f') return h - 'a' + 10;
                return h - 'A' + 10;
            };
            out.push_back(static_cast<char>((hex(value[i + 1]) << 4) | hex(value[i + 2])));
            i += 2;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string QueryParam(const std::string& query, const std::string& key)
{
    size_t pos = 0;
    while (pos <= query.size()) {
        size_t end = query.find('&', pos);
        if (end == std::string::npos) end = query.size();
        std::string part = query.substr(pos, end - pos);
        size_t eq = part.find('=');
        std::string name = UrlDecode(eq == std::string::npos ? part : part.substr(0, eq), true);
        if (name == key) {
            return eq == std::string::npos ? std::string() : UrlDecode(part.substr(eq + 1), true);
        }
        pos = end + 1;
    }
    return {};
}

struct HttpRequest {
    std::string method;
    std::string target;
    std::string path;
    std::string query;
    std::string body;
    std::string headersLower;
};

bool ReadHttpRequest(SOCKET socket, HttpRequest& request)
{
    std::string raw;
    raw.reserve(4096);
    char buffer[8192];
    size_t headerEnd = std::string::npos;
    while (headerEnd == std::string::npos) {
        int got = recv(socket, buffer, sizeof(buffer), 0);
        if (got <= 0) return false;
        raw.append(buffer, static_cast<size_t>(got));
        if (raw.size() > 64 * 1024) return false;
        headerEnd = raw.find("\r\n\r\n");
    }
    std::string headers = raw.substr(0, headerEnd);
    size_t lineEnd = headers.find("\r\n");
    std::string requestLine = headers.substr(0, lineEnd);
    size_t sp1 = requestLine.find(' ');
    size_t sp2 = requestLine.find(' ', sp1 == std::string::npos ? sp1 : sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos) return false;
    request.method = requestLine.substr(0, sp1);
    request.target = requestLine.substr(sp1 + 1, sp2 - sp1 - 1);

    size_t qpos = request.target.find('?');
    if (qpos == std::string::npos) {
        request.path = request.target;
    } else {
        request.path = request.target.substr(0, qpos);
        request.query = request.target.substr(qpos + 1);
    }

    size_t contentLength = 0;
    std::string lowerHeaders = Lower(headers);
    request.headersLower = lowerHeaders;
    size_t contentPos = lowerHeaders.find("content-length:");
    if (contentPos != std::string::npos) {
        size_t valueStart = contentPos + std::strlen("content-length:");
        size_t valueEnd = lowerHeaders.find("\r\n", valueStart);
        std::string value = Trim(lowerHeaders.substr(valueStart,
            valueEnd == std::string::npos ? std::string::npos : valueEnd - valueStart));
        char* endPtr = nullptr;
        unsigned long long parsed = std::strtoull(value.c_str(), &endPtr, 10);
        if (!endPtr || *endPtr != '\0') return false;
        contentLength = static_cast<size_t>(parsed);
    }
    if (contentLength > kMaxBodySize) return false;

    request.body = raw.substr(headerEnd + 4);
    while (request.body.size() < contentLength) {
        int got = recv(socket, buffer, sizeof(buffer), 0);
        if (got <= 0) break;
        request.body.append(buffer, static_cast<size_t>(got));
        if (request.body.size() > kMaxBodySize) return false;
    }
    if (request.body.size() > contentLength) request.body.resize(contentLength);
    return true;
}

bool NormalizePath(const std::string& path, std::string& out)
{
    char buffer[MAX_PATH * 4];
    DWORD length = GetFullPathNameA(path.c_str(), sizeof(buffer), buffer, nullptr);
    if (!length || length >= sizeof(buffer)) return false;
    out.assign(buffer, length);
    for (char& c : out) if (c == '/') c = '\\';
    return true;
}

bool ResolveScriptPath(const GamePaths& paths, const std::string& raw, std::string& fullPath,
                       std::string& relativePath, std::string& error)
{
    if (raw.empty()) {
        error = "path is required";
        return false;
    }
    if (raw[0] == '/' || raw[0] == '\\' || (raw.size() > 2 && raw[1] == ':')) {
        error = "path must be relative to the scripts directory";
        return false;
    }
    std::string rel = raw;
    for (char& c : rel) if (c == '/') c = '\\';
    if (rel.find("..") != std::string::npos) {
        error = "path traversal is not allowed";
        return false;
    }
    std::string baseFull;
    if (!NormalizePath(paths.ScriptsDir(), baseFull)) {
        error = "cannot resolve scripts directory";
        return false;
    }
    std::string candidate;
    if (!NormalizePath(baseFull + "\\" + rel, candidate)) {
        error = "cannot resolve script path";
        return false;
    }
    std::string basePrefix = baseFull;
    if (!basePrefix.empty() && basePrefix.back() != '\\') basePrefix.push_back('\\');
    std::string candidateLower = Lower(candidate);
    std::string prefixLower = Lower(basePrefix);
    if (candidateLower.size() <= prefixLower.size() ||
        candidateLower.compare(0, prefixLower.size(), prefixLower) != 0) {
        error = "path must stay inside the scripts directory";
        return false;
    }
    fullPath = candidate;
    relativePath = candidate.substr(basePrefix.size());
    return true;
}

std::string ReadLogTail(const std::string& path, size_t maxBytes, int maxLines)
{
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0) {
        CloseHandle(file);
        return {};
    }
    uint64_t available = static_cast<uint64_t>(size.QuadPart);
    uint64_t toRead = std::min<uint64_t>(available, std::max<size_t>(maxBytes, 4096));
    LARGE_INTEGER pos{};
    pos.QuadPart = static_cast<LONGLONG>(available - toRead);
    SetFilePointerEx(file, pos, nullptr, FILE_BEGIN);
    std::string data(static_cast<size_t>(toRead), '\0');
    DWORD read = 0;
    ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &read, nullptr);
    CloseHandle(file);
    data.resize(read);
    if (maxLines > 0) {
        int seen = 0;
        size_t cut = data.size();
        while (cut > 0) {
            --cut;
            if (data[cut] == '\n') {
                ++seen;
                if (seen >= maxLines) {
                    ++cut;
                    break;
                }
            }
        }
        if (cut > 0 && cut < data.size()) data.erase(0, cut);
    }
    return data;
}

LuaScript* FindLoadedScript(ScriptEngine& engine, const std::string& query,
                            const std::string& resolvedFull)
{
    if (query.empty() && resolvedFull.empty()) return nullptr;
    bool numeric = !query.empty();
    for (char c : query) {
        if (!std::isdigit(static_cast<unsigned char>(c))) { numeric = false; break; }
    }
    if (numeric) {
        if (LuaScript* byId = engine.FindScriptById(static_cast<uint32_t>(std::strtoul(query.c_str(), nullptr, 10))))
            return byId;
    }
    if (!query.empty()) {
        if (LuaScript* byName = engine.FindScriptByName(query)) return byName;
    }
    for (LuaScript* script : engine.GetScripts()) {
        if (!script) continue;
        if (!resolvedFull.empty() && fs::EqualsIgnoreCase(script->Path(), resolvedFull)) return script;
        if (!query.empty() && fs::EqualsIgnoreCase(fs::BaseName(script->Path()), query)) return script;
    }
    return nullptr;
}

void PngWriteCallback(void* context, void* data, int size)
{
    auto* out = static_cast<std::vector<uint8_t>*>(context);
    if (!out || !data || size <= 0) return;
    const auto* bytes = static_cast<const uint8_t*>(data);
    out->insert(out->end(), bytes, bytes + size);
}

bool CaptureBackbufferPng(void* devicePtr, std::vector<uint8_t>& png, std::string& error)
{
    auto* device = static_cast<IDirect3DDevice9*>(devicePtr);
    if (!device) {
        error = "D3D9 device is not available";
        return false;
    }
    IDirect3DSurface9* target = nullptr;
    if (FAILED(device->GetRenderTarget(0, &target)) || !target) {
        error = "GetRenderTarget failed (device lost or game minimized)";
        return false;
    }
    D3DSURFACE_DESC desc{};
    if (FAILED(target->GetDesc(&desc)) || desc.Width == 0 || desc.Height == 0) {
        target->Release();
        error = "cannot query render target description";
        return false;
    }
    if (desc.Format != D3DFMT_A8R8G8B8 && desc.Format != D3DFMT_X8R8G8B8 &&
        desc.Format != D3DFMT_A8B8G8R8 && desc.Format != D3DFMT_X8B8G8R8) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "unsupported backbuffer format %d", static_cast<int>(desc.Format));
        target->Release();
        error = buf;
        return false;
    }

    IDirect3DSurface9* resolve = nullptr;
    HRESULT hr = device->CreateRenderTarget(desc.Width, desc.Height, desc.Format,
                                            D3DMULTISAMPLE_NONE, 0, FALSE, &resolve, nullptr);
    if (FAILED(hr) || !resolve) {
        target->Release();
        error = "CreateRenderTarget failed";
        return false;
    }
    hr = device->StretchRect(target, nullptr, resolve, nullptr, D3DTEXF_NONE);
    target->Release();
    if (FAILED(hr)) {
        resolve->Release();
        error = "StretchRect failed";
        return false;
    }

    IDirect3DSurface9* systemSurface = nullptr;
    hr = device->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format,
                                             D3DPOOL_SYSTEMMEM, &systemSurface, nullptr);
    if (FAILED(hr) || !systemSurface) {
        resolve->Release();
        error = "CreateOffscreenPlainSurface failed";
        return false;
    }
    hr = device->GetRenderTargetData(resolve, systemSurface);
    resolve->Release();
    if (FAILED(hr)) {
        systemSurface->Release();
        error = "GetRenderTargetData failed";
        return false;
    }

    D3DLOCKED_RECT locked{};
    hr = systemSurface->LockRect(&locked, nullptr, D3DLOCK_READONLY);
    if (FAILED(hr)) {
        systemSurface->Release();
        error = "LockRect failed";
        return false;
    }
    const int width = static_cast<int>(desc.Width);
    const int height = static_cast<int>(desc.Height);
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    const bool swapRed = (desc.Format == D3DFMT_A8R8G8B8 || desc.Format == D3DFMT_X8R8G8B8);
    for (int y = 0; y < height; ++y) {
        const auto* src = reinterpret_cast<const uint8_t*>(locked.pBits) + y * locked.Pitch;
        uint8_t* dst = pixels.data() + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
        for (int x = 0; x < width; ++x) {
            uint8_t b = src[x * 4 + 0];
            uint8_t g = src[x * 4 + 1];
            uint8_t r = src[x * 4 + 2];
            uint8_t a = src[x * 4 + 3];
            dst[x * 4 + 0] = swapRed ? r : b;
            dst[x * 4 + 1] = g;
            dst[x * 4 + 2] = swapRed ? b : r;
            dst[x * 4 + 3] = 255;
            (void)a;
        }
    }
    systemSurface->UnlockRect();
    systemSurface->Release();

    png.clear();
    if (!stbi_write_png_to_func(&PngWriteCallback, &png, width, height, 4,
                                pixels.data(), width * 4) || png.empty()) {
        error = "PNG encoding failed";
        return false;
    }
    return true;
}

std::string ScriptJson(LuaScript* script)
{
    std::ostringstream out;
    out << "{\"id\":" << script->Id()
        << ",\"name\":" << JsonString(script->Name())
        << ",\"file\":" << JsonString(script->Path())
        << ",\"finished\":" << (script->IsFinished() ? "true" : "false")
        << ",\"paused\":" << (script->IsPaused() ? "true" : "false")
        << "}";
    return out.str();
}

std::string ListLoadedScripts(ScriptEngine& engine)
{
    std::ostringstream out;
    out << "[";
    bool first = true;
    for (LuaScript* script : engine.GetScripts()) {
        if (!script) continue;
        if (!first) out << ",";
        first = false;
        out << ScriptJson(script);
    }
    out << "]";
    return out.str();
}

std::vector<std::string> SplitCsv(const char* csv)
{
    std::vector<std::string> parts;
    if (!csv) return parts;
    std::string text = csv;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t comma = text.find(',', pos);
        if (comma == std::string::npos) comma = text.size();
        parts.push_back(text.substr(pos, comma - pos));
        if (comma == text.size()) break;
        pos = comma + 1;
    }
    return parts;
}

std::string Shorten(const std::string& text, size_t limit)
{
    if (text.size() <= limit) return text;
    return text.substr(0, limit) + "...";
}

void UnloadAllByPath(ScriptEngine& engine, const std::string& fullPath)
{
    for (int guard = 0; guard < 64; ++guard) {
        LuaScript* found = nullptr;
        for (LuaScript* script : engine.GetScripts()) {
            if (script && fs::EqualsIgnoreCase(script->Path(), fullPath)) {
                found = script;
                break;
            }
        }
        if (!found) return;
        if (!engine.UnloadScript(fullPath)) return;
    }
}

} // namespace

AiBridge::AiBridge(Logger& logger, const GamePaths& paths, GameMemory& game,
                   ScriptEngine& engine, Console& console)
    : logger_(logger), paths_(paths), game_(game), engine_(engine), console_(console)
{
    InitializeCriticalSection(&shotLock_);
    InitializeConditionVariable(&shotCv_);
    InitializeCriticalSection(&logLock_);
}

AiBridge::~AiBridge()
{
    Stop();
    DeleteCriticalSection(&logLock_);
    DeleteCriticalSection(&shotLock_);
}

DWORD WINAPI AiBridge::WorkerProc(LPVOID param)
{
    static_cast<AiBridge*>(param)->Worker();
    return 0;
}

bool AiBridge::Start()
{
    if (running_.load()) return true;
    const char* portEnv = std::getenv("MOONLOADER_AI_PORT");
    if (portEnv && *portEnv) {
        int parsed = std::atoi(portEnv);
        if (parsed > 0 && parsed < 65536) port_ = static_cast<uint16_t>(parsed);
    }

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        logger_.Warning("AI bridge: WSAStartup failed");
        return false;
    }
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) {
        logger_.Warning("AI bridge: socket() failed");
        WSACleanup();
        return false;
    }
    BOOL reuse = TRUE;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port_);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        listen(listener, 16) != 0) {
        logger_.Warning("AI bridge: cannot bind 127.0.0.1:" + std::to_string(port_) +
                        " (port may already be in use)");
        closesocket(listener);
        WSACleanup();
        return false;
    }
    listenSocket_.store(static_cast<uintptr_t>(listener));
    running_.store(true);
    worker_ = CreateThread(nullptr, 0, &AiBridge::WorkerProc, this, 0, nullptr);
    if (!worker_) {
        running_.store(false);
        closesocket(listener);
        listenSocket_.store(static_cast<uintptr_t>(-1));
        WSACleanup();
        return false;
    }
    logger_.Info("AI bridge: http://127.0.0.1:" + std::to_string(port_) + "/");
    return true;
}

void AiBridge::Stop()
{
    if (!running_.exchange(false)) return;
    EnterCriticalSection(&shotLock_);
    if (!shotDone_) {
        shotPending_ = false;
        shotDone_ = true;
        shotOk_ = false;
        shotError_ = "AI bridge stopped";
        WakeAllConditionVariable(&shotCv_);
    }
    LeaveCriticalSection(&shotLock_);
    if (worker_) {
        WaitForSingleObject(worker_, 2000);
        CloseHandle(worker_);
        worker_ = nullptr;
    }
    uintptr_t raw = listenSocket_.exchange(static_cast<uintptr_t>(-1));
    if (raw != static_cast<uintptr_t>(-1)) closesocket(static_cast<SOCKET>(raw));
    WSACleanup();
}

void AiBridge::Worker()
{
    while (running_.load()) {
        SOCKET listener = static_cast<SOCKET>(listenSocket_.load());
        if (listener == INVALID_SOCKET || listener == static_cast<SOCKET>(-1)) break;
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(listener, &readSet);
        timeval timeout{};
        timeout.tv_sec = 0;
        timeout.tv_usec = 200000;
        int ready = select(0, &readSet, nullptr, nullptr, &timeout);
        if (!running_.load()) break;
        if (ready <= 0) continue;
        sockaddr_in clientAddr{};
        int clientLen = sizeof(clientAddr);
        SOCKET client = accept(listener, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
        if (client == INVALID_SOCKET) {
            if (!running_.load()) break;
            Sleep(10);
            continue;
        }
        DWORD recvTimeout = 5000;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&recvTimeout), sizeof(recvTimeout));
        HandleClient(static_cast<uintptr_t>(client));
        closesocket(client);
    }
}

std::vector<AiBridge::RequestLogEntry> AiBridge::RecentRequests() const
{
    std::vector<RequestLogEntry> result;
    EnterCriticalSection(&logLock_);
    result.assign(requests_.begin(), requests_.end());
    LeaveCriticalSection(&logLock_);
    return result;
}

uint64_t AiBridge::TotalRequests() const
{
    EnterCriticalSection(&logLock_);
    uint64_t total = totalRequests_;
    LeaveCriticalSection(&logLock_);
    return total;
}

bool AiBridge::SetMicrophoneEnabled(bool enabled, std::string* error)
{
    if (!enabled) {
        mic_.Stop();
        return true;
    }
    if (!mic_.Start()) {
        if (error) *error = mic_.LastError();
        return false;
    }
    return true;
}

std::string AiBridge::LastVoiceText() const
{
    EnterCriticalSection(&logLock_);
    std::string result = lastVoiceText_;
    LeaveCriticalSection(&logLock_);
    return result;
}

bool AiBridge::SubmitTextMessage(const std::string& text)
{
    std::string trimmed = Trim(text);
    if (trimmed.empty()) return false;
    EnterCriticalSection(&logLock_);
    textQueue_.push_back(trimmed);
    while (textQueue_.size() > 64) textQueue_.pop_front();
    LeaveCriticalSection(&logLock_);
    console_.Print("[Text] " + trimmed, ConsoleLevel::Output);
    return true;
}

bool AiBridge::PopTextMessage(std::string& out)
{
    EnterCriticalSection(&logLock_);
    if (textQueue_.empty()) {
        LeaveCriticalSection(&logLock_);
        return false;
    }
    out = textQueue_.front();
    textQueue_.pop_front();
    LeaveCriticalSection(&logLock_);
    return true;
}

bool AiBridge::RequestScreenshot(std::vector<uint8_t>& png, std::string& error)
{
    EnterCriticalSection(&shotLock_);
    shotPending_ = true;
    shotDone_ = false;
    shotOk_ = false;
    shotData_.clear();
    shotError_.clear();
    LeaveCriticalSection(&shotLock_);

    const ULONGLONG start = GetTickCount64();
    bool done = false;
    EnterCriticalSection(&shotLock_);
    while (!shotDone_ && GetTickCount64() - start < 5000) {
        if (!SleepConditionVariableCS(&shotCv_, &shotLock_, 100)) {
            if (GetLastError() != ERROR_TIMEOUT) break;
        }
    }
    done = shotDone_;
    if (done) {
        png = shotData_;
        error = shotError_;
    } else {
        shotPending_ = false;
        error = "screenshot timed out waiting for a rendered frame";
    }
    LeaveCriticalSection(&shotLock_);
    return done && shotOk_;
}

void AiBridge::OnEndScene(void* device)
{
    bool pending = false;
    EnterCriticalSection(&shotLock_);
    if (shotPending_ && !shotDone_) {
        pending = true;
        shotPending_ = false;
    }
    LeaveCriticalSection(&shotLock_);
    if (!pending) return;

    std::vector<uint8_t> png;
    std::string error;
    bool ok = CaptureBackbufferPng(device, png, error);

    EnterCriticalSection(&shotLock_);
    shotData_ = std::move(png);
    shotError_ = error;
    shotOk_ = ok;
    shotDone_ = true;
    WakeAllConditionVariable(&shotCv_);
    LeaveCriticalSection(&shotLock_);
}

void AiBridge::HandleClient(uintptr_t clientRaw)
{
    SOCKET client = static_cast<SOCKET>(clientRaw);
    HttpRequest request;
    if (!ReadHttpRequest(client, request)) return;

    {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        char stamp[16];
        std::snprintf(stamp, sizeof(stamp), "%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
        EnterCriticalSection(&logLock_);
        ++totalRequests_;
        requests_.push_back(RequestLogEntry{stamp, request.method, request.target});
        while (requests_.size() > 120) requests_.pop_front();
        LeaveCriticalSection(&logLock_);
    }

    if (request.method == "OPTIONS") {
        SendResponse(client, 204, "No Content", "text/plain", nullptr, 0);
        return;
    }
    if (!SecurityManager::Instance().IsAiAuthorized(request.headersLower, request.query)) {
        const char* body = "{\"ok\":false,\"error\":\"unauthorized\"}";
        SendResponse(client, 401, "Unauthorized", "application/json; charset=utf-8", body, std::strlen(body));
        return;
    }

    const std::string path = request.path;
    if (request.method == "GET" && (path == "/" || path == "/api")) {
        std::string json =
            "{\"ok\":true,\"name\":\"VCS20 MoonLoader AI Bridge\",\"version\":" + JsonString(common::PluginVersion) +
            ",\"endpoints\":{"
            "\"GET /api/status\":\"game, player, loaded scripts, SCM state\","
            "\"GET /api/scripts\":\"loaded scripts and files in scripts/\","
            "\"GET /api/scripts/read?path=file.lua\":\"read script file\","
            "\"PUT /api/scripts/write?path=file.lua[&reload=1]\":\"write raw Lua source (body)\","
            "\"POST /api/scripts/delete?path=file.lua\":\"unload and delete script\","
            "\"POST /api/scripts/load?path=file.lua\":\"load script from disk\","
            "\"POST /api/scripts/reload?path=file.lua\":\"reload one script (or all when path omitted)\","
            "\"POST /api/scripts/unload?query=name|id|file.lua\":\"unload script\","
            "\"POST /api/scripts/pause?query=name|id|file.lua\":\"pause script\","
            "\"POST /api/scripts/resume?query=name|id|file.lua\":\"resume script\","
            "\"POST /api/console/exec\":\"execute a console command (body or ?cmd=)\","
            "\"POST /api/lua\":\"evaluate Lua in console Lua state (body or ?code=)\","
            "\"GET /api/scm/search?q=driveby\":\"search the 1314 VCS SCM commands with exact signatures\","
            "\"GET /api/log?lines=200\":\"tail moonloader.log\","
            "\"GET /api/screenshot\":\"return current frame as PNG\","
            "\"POST /api/console/open|close\":\"open/close F1 console\","
            "\"POST /api/console/print\":\"append text to the console log\","
            "\"POST /api/assistant/text\":\"send a text message to the connected AI (Live Edit input)\","
            "\"GET /api/assistant/next\":\"pop next queued text message for the voice/text AI bridge\","
            "\"GET /api/mic/status\":\"microphone listening state, level, duration\","
            "\"POST /api/mic/start|stop\":\"toggle microphone capture\","
            "\"GET /api/mic/latest.wav?seconds=10\":\"last N seconds of 16 kHz mono PCM WAV\","
            "\"POST /api/voice\":\"deliver transcript text to Lua onVoiceCommand(text) scripts\","
            "\"POST /api/audio/play\":\"play raw WAV bytes through the game speakers (async)\","
            "\"POST /api/audio/stop\":\"stop current AI voice playback\","
            "\"GET /api/audio/status\":\"speaker playback state\""
            "}}";
        SendJson(client, 200, "OK", json);
        return;
    }

    if (request.method == "GET" && path == "/api/status") {
        bool playerAvailable = false;
        float px = 0, py = 0, pz = 0;
        SafePatch::Run([&]() {
            playerAvailable = game_.IsPlayerAvailable();
            if (playerAvailable) game_.GetPlayerPosition(px, py, pz);
        });
        std::string scriptsJson;
        bool consoleOpen = false;
        {
            LuaLockGuard lock(engine_);
            scriptsJson = ListLoadedScripts(engine_);
            consoleOpen = console_.IsOpen();
        }
        char pos[160];
        if (playerAvailable) {
            std::snprintf(pos, sizeof(pos), "[%.3f,%.3f,%.3f]", px, py, pz);
        } else {
            std::snprintf(pos, sizeof(pos), "null");
        }
        std::ostringstream out;
        out << "{\"ok\":true,\"version\":" << JsonString(common::PluginVersion)
            << ",\"port\":" << port_
            << ",\"scripts_dir\":" << JsonString(paths_.ScriptsDir())
            << ",\"log_path\":" << JsonString(paths_.LogPath())
            << ",\"scm_available\":" << (ScmBridge::IsAvailable() ? "true" : "false")
            << ",\"player_available\":" << (playerAvailable ? "true" : "false")
            << ",\"player_pos\":" << pos
            << ",\"console_open\":" << (consoleOpen ? "true" : "false")
            << ",\"scripts\":" << scriptsJson
            << "}";
        SendJson(client, 200, "OK", out.str());
        return;
    }

    if (request.method == "GET" && path == "/api/scripts") {
        std::string loadedJson;
        {
            LuaLockGuard lock(engine_);
            loadedJson = ListLoadedScripts(engine_);
        }
        std::vector<fs::FileEntry> files;
        fs::ScanFiles(paths_.ScriptsDir(), files);
        std::ostringstream out;
        out << "{\"ok\":true,\"loaded\":" << loadedJson << ",\"files\":[";
        bool first = true;
        for (const auto& file : files) {
            if (!first) out << ",";
            first = false;
            out << "{\"path\":" << JsonString(file.relativePath)
                << ",\"size\":" << file.size
                << ",\"modified\":" << file.modified << "}";
        }
        out << "]}";
        SendJson(client, 200, "OK", out.str());
        return;
    }

    if (request.method == "GET" && path == "/api/scripts/read") {
        std::string full, rel, error;
        if (!ResolveScriptPath(paths_, QueryParam(request.query, "path"), full, rel, error)) {
            SendError(client, 400, "Bad Request", error);
            return;
        }
        std::string content;
        if (!fs::ReadTextFile(full, content, error, kMaxBodySize)) {
            SendError(client, 404, "Not Found", error);
            return;
        }
        SendText(client, 200, "OK", content);
        return;
    }

    if ((request.method == "PUT" || request.method == "POST") && path == "/api/scripts/write") {
        std::string full, rel, error;
        if (!ResolveScriptPath(paths_, QueryParam(request.query, "path"), full, rel, error)) {
            SendError(client, 400, "Bad Request", error);
            return;
        }
        if (fs::IsDirectory(full)) {
            SendError(client, 400, "Bad Request", "path is a directory");
            return;
        }
        console_.Print("[AI] write " + rel + " (" + std::to_string(request.body.size()) + " bytes)", ConsoleLevel::Info);
        if (!fs::WriteTextFile(full, request.body, error)) {
            SendError(client, 500, "Internal Server Error", error);
            return;
        }
        bool reload = QueryParam(request.query, "reload") == "1" ||
                      Lower(QueryParam(request.query, "reload")) == "true";
        bool reloaded = false;
        std::string reloadError;
        if (reload) {
            LuaLockGuard lock(engine_);
            bool wasLoaded = false;
            for (LuaScript* script : engine_.GetScripts()) {
                if (script && fs::EqualsIgnoreCase(script->Path(), full)) { wasLoaded = true; break; }
            }
            if (wasLoaded) UnloadAllByPath(engine_, full);
            if (fs::Exists(full) && !fs::IsDirectory(full)) {
                reloaded = engine_.LoadScript(full) != nullptr;
                if (!reloaded) reloadError = "failed to load " + rel + " (syntax error? see log)";
            }
        }
        std::ostringstream out;
        out << "{\"ok\":true,\"path\":" << JsonString(rel)
            << ",\"bytes\":" << request.body.size()
            << ",\"reloaded\":" << (reloaded ? "true" : "false")
            << ",\"reload_error\":" << JsonString(reloadError) << "}";
        SendJson(client, 200, "OK", out.str());
        return;
    }

    if (request.method == "POST" && path == "/api/scripts/delete") {
        std::string full, rel, error;
        if (!ResolveScriptPath(paths_, QueryParam(request.query, "path"), full, rel, error)) {
            SendError(client, 400, "Bad Request", error);
            return;
        }
        {
            LuaLockGuard lock(engine_);
            UnloadAllByPath(engine_, full);
        }
        if (!fs::Exists(full)) {
            SendError(client, 404, "Not Found", "file not found: " + rel);
            return;
        }
        console_.Print("[AI] delete script " + rel, ConsoleLevel::Info);
        if (!DeleteFileA(full.c_str())) {
            SendError(client, 500, "Internal Server Error", "cannot delete file: " + rel);
            return;
        }
        SendJson(client, 200, "OK", std::string("{\"ok\":true,\"path\":") + JsonString(rel) + "}");
        return;
    }

    if (request.method == "POST" && path == "/api/scripts/load") {
        std::string full, rel, error;
        if (!ResolveScriptPath(paths_, QueryParam(request.query, "path"), full, rel, error)) {
            SendError(client, 400, "Bad Request", error);
            return;
        }
        if (!fs::Exists(full)) {
            SendError(client, 404, "Not Found", "file not found: " + rel);
            return;
        }
        console_.Print("[AI] load script " + rel, ConsoleLevel::Info);
        LuaScript* loaded = nullptr;
        {
            LuaLockGuard lock(engine_);
            UnloadAllByPath(engine_, full);
            loaded = engine_.LoadScript(full);
        }
        if (!loaded) {
            SendError(client, 500, "Internal Server Error", "failed to load " + rel + " (see log)");
            return;
        }
        SendJson(client, 200, "OK", std::string("{\"ok\":true,\"script\":") + ScriptJson(loaded) + "}");
        return;
    }

    if (request.method == "POST" && path == "/api/scripts/reload") {
        std::string rawPath = QueryParam(request.query, "path");
        if (rawPath.empty()) {
            console_.Print("[AI] reload all scripts", ConsoleLevel::Info);
            {
                LuaLockGuard lock(engine_);
                engine_.ReloadAll();
            }
            std::string scriptsJson;
            {
                LuaLockGuard lock(engine_);
                scriptsJson = ListLoadedScripts(engine_);
            }
            SendJson(client, 200, "OK", std::string("{\"ok\":true,\"reloaded\":\"all\",\"scripts\":") + scriptsJson + "}");
            return;
        }
        std::string full, rel, error;
        if (!ResolveScriptPath(paths_, rawPath, full, rel, error)) {
            SendError(client, 400, "Bad Request", error);
            return;
        }
        console_.Print("[AI] reload script " + rel, ConsoleLevel::Info);
        LuaScript* reloaded = nullptr;
        {
            LuaLockGuard lock(engine_);
            bool wasLoaded = false;
            for (LuaScript* script : engine_.GetScripts()) {
                if (script && fs::EqualsIgnoreCase(script->Path(), full)) { wasLoaded = true; break; }
            }
            if (wasLoaded) {
                UnloadAllByPath(engine_, full);
                if (fs::Exists(full)) reloaded = engine_.LoadScript(full);
                else error = "script file not found: " + rel;
            } else if (fs::Exists(full)) {
                reloaded = engine_.LoadScript(full);
            } else {
                error = "script not loaded and file not found: " + rel;
            }
        }
        if (!reloaded) {
            SendError(client, 404, "Not Found", error.empty() ? ("failed to reload " + rel) : error);
            return;
        }
        SendJson(client, 200, "OK", std::string("{\"ok\":true,\"script\":") + ScriptJson(reloaded) + "}");
        return;
    }

    if (request.method == "POST" && (path == "/api/scripts/unload" ||
                                      path == "/api/scripts/pause" ||
                                      path == "/api/scripts/resume")) {
        std::string query = QueryParam(request.query, "query");
        std::string rawPath = QueryParam(request.query, "path");
        if (query.empty()) query = rawPath;
        std::string full, rel, error;
        if (!rawPath.empty()) ResolveScriptPath(paths_, rawPath, full, rel, error);
        bool ok = false;
        if (path == "/api/scripts/unload") {
            LuaLockGuard lock(engine_);
            std::string q = full.empty() ? query : full;
            if (!q.empty()) {
                if (!full.empty()) {
                    bool had = false;
                    for (LuaScript* s : engine_.GetScripts()) {
                        if (s && fs::EqualsIgnoreCase(s->Path(), full)) { had = true; break; }
                    }
                    if (had) { UnloadAllByPath(engine_, full); ok = true; }
                } else {
                    ok = engine_.UnloadScript(q);
                }
            }
        } else {
            LuaLockGuard lock(engine_);
            LuaScript* target = FindLoadedScript(engine_, query, full);
            if (target) {
                if (path == "/api/scripts/pause") target->Pause();
                else target->Resume();
                ok = true;
            }
        }
        if (!ok) {
            SendError(client, 404, "Not Found", "script not found: " + query);
            return;
        }
        SendJson(client, 200, "OK", "{\"ok\":true}");
        return;
    }

    if (request.method == "POST" && path == "/api/console/exec") {
        std::string command = request.body.empty() ? QueryParam(request.query, "cmd") : Trim(request.body);
        if (command.empty()) {
            SendError(client, 400, "Bad Request", "command body is empty");
            return;
        }
        console_.Print("[AI] console: " + Shorten(command, 160), ConsoleLevel::Info);
        bool ok = false;
        std::string output;
        {
            LuaLockGuard lock(engine_);
            output = console_.ExecuteAndCapture(command, ok);
        }
        SendJson(client, 200, "OK", std::string("{\"ok\":") + (ok ? "true" : "false") +
                              ",\"output\":" + JsonString(output) + "}");
        return;
    }

    if (request.method == "POST" && path == "/api/lua") {
        std::string code = request.body.empty() ? QueryParam(request.query, "code") : request.body;
        if (Trim(code).empty()) {
            SendError(client, 400, "Bad Request", "lua code is empty");
            return;
        }
        console_.Print("[AI] lua: " + Shorten(Trim(code), 160), ConsoleLevel::Info);
        bool ok = false;
        std::string output;
        {
            LuaLockGuard lock(engine_);
            output = console_.EvalLuaAndCapture(code, ok);
        }
        SendJson(client, 200, "OK", std::string("{\"ok\":") + (ok ? "true" : "false") +
                              ",\"output\":" + JsonString(output) + "}");
        return;
    }

    if (request.method == "POST" && path == "/api/assistant/text") {
        std::string text = request.body.empty() ? QueryParam(request.query, "text") : request.body;
        if (!SubmitTextMessage(text)) {
            SendError(client, 400, "Bad Request", "text is empty");
            return;
        }
        SendJson(client, 200, "OK", "{\"ok\":true}");
        return;
    }

    if (request.method == "GET" && path == "/api/assistant/next") {
        std::string text;
        if (PopTextMessage(text)) {
            SendJson(client, 200, "OK", std::string("{\"ok\":true,\"text\":") + JsonString(text) + "}");
        } else {
            SendJson(client, 200, "OK", "{\"ok\":true,\"text\":null}");
        }
        return;
    }

    if (request.method == "POST" && path == "/api/console/print") {
        std::string text = request.body.empty() ? QueryParam(request.query, "text") : request.body;
        if (text.empty()) {
            SendError(client, 400, "Bad Request", "text is empty");
            return;
        }
        std::string levelName = Lower(QueryParam(request.query, "level"));
        ConsoleLevel level = ConsoleLevel::Info;
        if (levelName == "output" || levelName == "raw") level = ConsoleLevel::Output;
        else if (levelName == "warn" || levelName == "warning") level = ConsoleLevel::Warning;
        else if (levelName == "error" || levelName == "err") level = ConsoleLevel::Error;
        else if (levelName == "debug") level = ConsoleLevel::Debug;
        else if (levelName == "success") level = ConsoleLevel::Success;
        console_.Print(text, level);
        SendJson(client, 200, "OK", "{\"ok\":true}");
        return;
    }

    if (request.method == "POST" && (path == "/api/console/open" || path == "/api/console/close")) {
        {
            LuaLockGuard lock(engine_);
            if (path == "/api/console/open") console_.Open();
            else console_.Close();
        }
        SendJson(client, 200, "OK", "{\"ok\":true}");
        return;
    }

    if (request.method == "GET" && path == "/api/mic/status") {
        Microphone::Status status = mic_.GetStatus();
        std::string lastVoice = LastVoiceText();
        std::ostringstream out;
        out << "{\"ok\":true"
            << ",\"listening\":" << (status.running ? "true" : "false")
            << ",\"sample_rate\":" << status.sampleRate
            << ",\"channels\":" << status.channels
            << ",\"bits\":" << status.bits
            << ",\"level\":" << status.level
            << ",\"total_samples\":" << status.totalSamples
            << ",\"chunks\":" << status.chunks
            << ",\"buffered_seconds\":" << status.bufferedSeconds
            << ",\"device\":" << JsonString(status.device)
            << ",\"error\":" << JsonString(status.error)
            << ",\"last_voice\":" << JsonString(lastVoice)
            << "}";
        SendJson(client, 200, "OK", out.str());
        return;
    }

    if (request.method == "POST" && (path == "/api/mic/start" || path == "/api/mic/stop" ||
                                      path == "/api/mic/enable")) {
        bool enable = (path == "/api/mic/start");
        if (path == "/api/mic/enable") {
            std::string on = QueryParam(request.query, "on");
            if (on.empty() && !request.body.empty()) on = Trim(request.body);
            enable = (on == "1" || Lower(on) == "true" || Lower(on) == "on");
        }
        std::string error;
        bool ok = SetMicrophoneEnabled(enable, &error);
        console_.Print(enable ? "[Voice] microphone listening" : "[Voice] microphone stopped",
                       enable ? ConsoleLevel::Success : ConsoleLevel::Info);
        if (!ok) {
            SendJson(client, 500, "Internal Server Error",
                     std::string("{\"ok\":false,\"error\":") + JsonString(error) + "}");
            return;
        }
        SendJson(client, 200, "OK", std::string("{\"ok\":true,\"listening\":") +
                                      (enable ? "true" : "false") + "}");
        return;
    }

    if (request.method == "GET" && path == "/api/mic/latest.wav") {
        int seconds = 10;
        std::string secParam = QueryParam(request.query, "seconds");
        if (!secParam.empty()) seconds = std::atoi(secParam.c_str());
        seconds = std::max(1, std::min(30, seconds));
        std::vector<uint8_t> wav;
        std::string error;
        if (!mic_.BuildWav(static_cast<size_t>(seconds), wav, error)) {
            SendError(client, 503, "Service Unavailable", error);
            return;
        }
        SendResponse(client, 200, "OK", "audio/wav", wav.data(), wav.size());
        return;
    }

    if (request.method == "POST" && path == "/api/voice") {
        std::string text = request.body.empty() ? QueryParam(request.query, "text") : request.body;
        text = Trim(text);
        if (text.empty()) {
            SendError(client, 400, "Bad Request", "transcript text is empty");
            return;
        }
        {
            EnterCriticalSection(&logLock_);
            lastVoiceText_ = text;
            LeaveCriticalSection(&logLock_);
        }
        {
            LuaLockGuard lock(engine_);
            engine_.BroadcastEvent("onVoiceCommand", [&](lua_State* state) {
                lua_pushlstring(state, text.data(), text.size());
            }, 1);
        }
        logger_.ScriptPrint("AI Voice", text);
        console_.Print("[Voice] " + text, ConsoleLevel::Success);
        SendJson(client, 200, "OK", std::string("{\"ok\":true,\"text\":") + JsonString(text) + "}");
        return;
    }

    if (request.method == "POST" && path == "/api/audio/play") {
        if (request.body.empty()) {
            SendError(client, 400, "Bad Request", "WAV body is empty");
            return;
        }
        std::vector<uint8_t> wav(request.body.begin(), request.body.end());
        std::string error;
        if (!speaker_.PlayWav(wav, error)) {
            SendError(client, 400, "Bad Request", error);
            return;
        }
        Speaker::Status status = speaker_.GetStatus();
        console_.Print("[AI] voice reply (" + std::to_string(status.durationMs) + " ms)", ConsoleLevel::Info);
        std::ostringstream out;
        out << "{\"ok\":true,\"bytes\":" << status.bytes
            << ",\"duration_ms\":" << status.durationMs << "}";
        SendJson(client, 200, "OK", out.str());
        return;
    }

    if (request.method == "POST" && path == "/api/audio/stop") {
        speaker_.Stop();
        SendJson(client, 200, "OK", "{\"ok\":true}");
        return;
    }

    if (request.method == "GET" && path == "/api/audio/status") {
        Speaker::Status status = speaker_.GetStatus();
        std::ostringstream out;
        out << "{\"ok\":true,\"playing\":" << (status.playing ? "true" : "false")
            << ",\"bytes\":" << status.bytes
            << ",\"duration_ms\":" << status.durationMs << "}";
        SendJson(client, 200, "OK", out.str());
        return;
    }

    if (request.method == "GET" && path == "/api/scm/search") {
        std::string query = QueryParam(request.query, "q");
        if (query.empty()) query = QueryParam(request.query, "query");
        std::string limitParam = QueryParam(request.query, "limit");
        size_t limit = limitParam.empty() ? 60 : static_cast<size_t>(std::max(1, std::min(200, std::atoi(limitParam.c_str()))));
        std::vector<const ScmCommandInfo*> commands = ScmBridge::SearchCommands(query, limit);
        std::ostringstream out;
        out << "{\"ok\":true,\"query\":" << JsonString(query) << ",\"count\":" << commands.size() << ",\"commands\":[";
        bool first = true;
        for (const ScmCommandInfo* info : commands) {
            if (!first) out << ",";
            first = false;
            int argCount = info->args ? static_cast<int>(std::strlen(info->args)) : 0;
            std::string inputs, outputs;
            for (int i = 0; i < argCount; ++i) {
                bool isOutput = ((info->outputMask >> i) & 1) != 0;
                char arg = info->args[i];
                char type = (info->types && info->types[i]) ? info->types[i] : 'i';
                if (isOutput) { outputs.push_back(type); }
                else { inputs.push_back(arg); }
            }
            char opcode[16];
            std::snprintf(opcode, sizeof(opcode), "0x%04X", static_cast<unsigned>(info->opcode));
            ScmCommandMetadata meta{};
            ScmBridge::GetCommandMetadata(info->opcode, meta);
            out << "{\"opcode\":" << JsonString(opcode)
                << ",\"name\":" << JsonString(info->name ? info->name : "")
                << ",\"args\":" << JsonString(info->args ? info->args : "")
                << ",\"types\":" << JsonString(info->types ? info->types : "")
                << ",\"inputs\":" << JsonString(inputs)
                << ",\"outputs\":" << JsonString(outputs)
                << ",\"output_mask\":" << info->outputMask
                << ",\"condition\":" << (info->condition ? "true" : "false")
                << ",\"description\":" << JsonString(meta.description ? meta.description : "");
            out << ",\"parameters\":[";
            bool firstParam = true;
            auto emitParams = [&](const char* namesCsv, const char* typesCsv, const char* direction) {
                std::vector<std::string> names = SplitCsv(namesCsv);
                std::vector<std::string> types = SplitCsv(typesCsv);
                size_t count = std::max(names.size(), types.size());
                for (size_t pi = 0; pi < count; ++pi) {
                    std::string pname = pi < names.size() ? names[pi] : "";
                    std::string ptype = pi < types.size() ? types[pi] : "";
                    if (pname.empty() && ptype.empty()) continue;
                    if (pname.empty()) pname = "arg" + std::to_string(pi + 1);
                    if (!firstParam) out << ",";
                    firstParam = false;
                    out << "{\"name\":" << JsonString(pname)
                        << ",\"type\":" << JsonString(ptype)
                        << ",\"direction\":" << JsonString(direction) << "}";
                }
            };
            emitParams(meta.inputNames, meta.inputTypes, "in");
            emitParams(meta.outputNames, meta.outputTypes, "out");
            out << "]}";        }
        out << "]}";
        SendJson(client, 200, "OK", out.str());
        return;
    }

    if (request.method == "GET" && path == "/api/log") {
        int lines = 0;
        std::string linesParam = QueryParam(request.query, "lines");
        if (!linesParam.empty()) lines = std::max(0, std::atoi(linesParam.c_str()));
        std::string bytesParam = QueryParam(request.query, "bytes");
        size_t maxBytes = bytesParam.empty() ? 65536 : static_cast<size_t>(std::max(1024, std::atoi(bytesParam.c_str())));
        maxBytes = std::min<size_t>(maxBytes, 2 * 1024 * 1024);
        std::string data = ReadLogTail(paths_.LogPath(), maxBytes, lines);
        SendText(client, 200, "OK", data);
        return;
    }

    if (request.method == "GET" && path == "/api/screenshot") {
        std::vector<uint8_t> png;
        std::string error;
        if (!RequestScreenshot(png, error)) {
            SendError(client, 503, "Service Unavailable", error);
            return;
        }
        SendResponse(client, 200, "OK", "image/png", png.data(), png.size());
        return;
    }

    SendError(client, 404, "Not Found", "unknown endpoint: " + request.method + " " + request.path);
}

} // namespace moonloader
