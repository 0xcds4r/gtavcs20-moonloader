#include "Security.hpp"

#include "Logger.hpp"

#include <windows.h>
#include <bcrypt.h>

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace moonloader {

namespace {

std::string Trim(std::string value)
{
    size_t start = value.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    size_t end = value.find_last_not_of(" \t\r\n");
    return value.substr(start, end - start + 1);
}

std::string Lower(std::string value)
{
    for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}

std::string BaseName(const std::string& path)
{
    size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool ReadWholeFile(const std::string& path, std::string& out)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) return false;
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    out = buffer.str();
    return true;
}

std::string EscapeLuaString(const std::string& value)
{
    std::string out;
    out.reserve(value.size() + 8);
    for (char c : value) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out.push_back(c);
    }
    return out;
}

std::vector<std::string> SplitList(const std::string& value)
{
    std::vector<std::string> result;
    std::string current;
    for (char c : value) {
        if (c == ',' || c == ';') {
            std::string item = Trim(current);
            if (!item.empty()) result.push_back(item);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    std::string item = Trim(current);
    if (!item.empty()) result.push_back(item);
    return result;
}

} // namespace

bool SecurityConfig::Load(const std::string& scriptsDir)
{
    std::string path = scriptsDir;
    if (!path.empty() && path.back() != '\\' && path.back() != '/') path += '\\';
    path += "moonloader_security.ini";
    std::ifstream stream(path);
    if (!stream) return false;
    std::string line;
    while (std::getline(stream, line)) {
        std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') continue;
        size_t eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        std::string key = Lower(Trim(trimmed.substr(0, eq)));
        std::string value = Trim(trimmed.substr(eq + 1));
        if (key == "mode") {
            sandboxMode = Lower(value) == "sandbox";
        } else if (key == "sandbox") {
            sandboxMode = Lower(value) == "1" || Lower(value) == "true" || Lower(value) == "on";
        } else if (key == "warn_unsigned") {
            warnUnsigned = Lower(value) != "0" && Lower(value) != "false" && Lower(value) != "off";
        } else if (key == "trusted") {
            for (const auto& item : SplitList(value)) trustedScripts.push_back(Lower(item));
        } else if (key == "allow_paths") {
            for (const auto& item : SplitList(value)) allowedPaths.push_back(item);
        } else if (key == "rsa_modulus") {
            rsaModulusHex = value;
        } else if (key == "rsa_exponent") {
            rsaExponentHex = value;
        } else if (key == "ai_bridge_token") {
            aiBridgeToken = value;
        }
    }
    const char* envToken = std::getenv("MOONLOADER_AI_TOKEN");
    if (envToken && *envToken) aiBridgeToken = envToken;
    return true;
}

bool SecurityConfig::IsTrustedName(const std::string& filename) const
{
    std::string lower = Lower(BaseName(filename));
    for (const auto& item : trustedScripts) {
        if (Lower(BaseName(item)) == lower) return true;
    }
    return false;
}

bool ScriptSignatureVerifier::Base64Decode(const std::string& input, std::vector<uint8_t>& output)
{
    output.clear();
    int value = 0;
    int bits = -8;
    for (unsigned char c : input) {
        if (std::isspace(c)) continue;
        int index = -1;
        if (c >= 'A' && c <= 'Z') index = c - 'A';
        else if (c >= 'a' && c <= 'z') index = c - 'a' + 26;
        else if (c >= '0' && c <= '9') index = c - '0' + 52;
        else if (c == '+') index = 62;
        else if (c == '/') index = 63;
        else if (c == '=') break;
        else return false;
        value = (value << 6) + index;
        bits += 6;
        if (bits >= 0) {
            output.push_back(static_cast<uint8_t>((value >> bits) & 0xFF));
            bits -= 8;
        }
    }
    return !output.empty();
}

std::vector<uint8_t> ScriptSignatureVerifier::HexDecode(const std::string& hex)
{
    std::vector<uint8_t> bytes;
    int high = -1;
    for (char c : hex) {
        int v = -1;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        else continue;
        if (high < 0) high = v;
        else {
            bytes.push_back(static_cast<uint8_t>((high << 4) | v));
            high = -1;
        }
    }
    return bytes;
}

bool ScriptSignatureVerifier::VerifyRsaFile(const std::string& scriptPath, const SecurityConfig& config,
                                            std::string& detail)
{
    if (!config.HasPublicKey()) { detail = "no public key configured"; return false; }
    std::string scriptBytes;
    if (!ReadWholeFile(scriptPath, scriptBytes)) { detail = "cannot read script"; return false; }
    std::string sigText;
    if (!ReadWholeFile(scriptPath + ".sig", sigText)) { detail = "signature file missing"; return false; }
    std::vector<uint8_t> signature;
    if (!Base64Decode(sigText, signature)) { detail = "invalid base64 signature"; return false; }

    std::vector<uint8_t> modulus = HexDecode(config.rsaModulusHex);
    std::vector<uint8_t> exponent = HexDecode(config.rsaExponentHex);
    if (modulus.empty() || exponent.empty()) { detail = "invalid public key hex"; return false; }

    BCRYPT_ALG_HANDLE hashAlg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    BCRYPT_ALG_HANDLE rsaAlg = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = false;
    do {
        if (BCryptOpenAlgorithmProvider(&hashAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) break;
        DWORD objectLength = 0, resultLength = 0;
        if (BCryptGetProperty(hashAlg, BCRYPT_OBJECT_LENGTH,
                             reinterpret_cast<PUCHAR>(&objectLength), sizeof(objectLength),
                             &resultLength, 0) < 0) break;
        std::vector<UCHAR> hashObject(objectLength);
        if (BCryptCreateHash(hashAlg, &hash, hashObject.data(), objectLength, nullptr, 0, 0) < 0) break;
        if (BCryptHashData(hash, reinterpret_cast<PUCHAR>(scriptBytes.data()),
                           static_cast<ULONG>(scriptBytes.size()), 0) < 0) break;
        UCHAR hashValue[32] = {};
        if (BCryptFinishHash(hash, hashValue, sizeof(hashValue), 0) < 0) break;

        BCRYPT_RSAKEY_BLOB blob{};
        blob.Magic = BCRYPT_RSAPUBLIC_MAGIC;
        blob.BitLength = static_cast<ULONG>(modulus.size() * 8);
        blob.cbPublicExp = static_cast<ULONG>(exponent.size());
        blob.cbModulus = static_cast<ULONG>(modulus.size());
        std::vector<UCHAR> keyBlob(sizeof(blob) + exponent.size() + modulus.size());
        std::memcpy(keyBlob.data(), &blob, sizeof(blob));
        std::memcpy(keyBlob.data() + sizeof(blob), exponent.data(), exponent.size());
        std::memcpy(keyBlob.data() + sizeof(blob) + exponent.size(), modulus.data(), modulus.size());

        if (BCryptOpenAlgorithmProvider(&rsaAlg, BCRYPT_RSA_ALGORITHM, nullptr, 0) < 0) break;
        if (BCryptImportKeyPair(rsaAlg, nullptr, BCRYPT_RSAPUBLIC_BLOB, &key,
                                keyBlob.data(), static_cast<ULONG>(keyBlob.size()), 0) < 0) break;
        BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM};
        NTSTATUS status = BCryptVerifySignature(key, &padding, hashValue, sizeof(hashValue),
                                                signature.data(),
                                                static_cast<ULONG>(signature.size()), BCRYPT_PAD_PKCS1);
        if (status < 0) {
            detail = "invalid RSA signature";
            break;
        }
        ok = true;
        detail = "signature valid";
    } while (false);

    if (key) BCryptDestroyKey(key);
    if (rsaAlg) BCryptCloseAlgorithmProvider(rsaAlg, 0);
    if (hash) BCryptDestroyHash(hash);
    if (hashAlg) BCryptCloseAlgorithmProvider(hashAlg, 0);
    return ok;
}

std::vector<std::string> DangerousApiScanner::ScanFile(const std::string& path, bool& bytecode)
{
    bytecode = false;
    std::vector<std::string> findings;
    std::string data;
    if (!ReadWholeFile(path, data)) return findings;
    if (!data.empty() && static_cast<unsigned char>(data[0]) == 0x1B) {
        bytecode = true;
        findings.push_back("Lua bytecode (static scan unavailable)");
        return findings;
    }
    std::string lower = Lower(data);
    struct Rule { const char* label; const char* needle; };
    static const Rule rules[] = {
        {"ffi", "ffi."},
        {"ffi.load", "ffi.load"},
        {"memory.write", "memory.write"},
        {"memory.alloc", "memory.alloc"},
        {"memory.protect", "memory.protect"},
        {"memory.call", "memory.call"},
        {"memory.hook", "memory.hook"},
        {"os.execute", "os.execute"},
        {"io.popen", "io.popen"},
        {"package.loadlib", "loadlib"},
        {"network/socket", "socket."},
        {"network/http", "socket.http"},
        {"network/ssl", "ssl."},
        {"debug hook", "debug.sethook"},
    };
    for (const Rule& rule : rules) {
        if (lower.find(rule.needle) != std::string::npos) findings.push_back(rule.label);
    }
    return findings;
}

bool ScriptSandbox::Apply(lua_State* state, const std::string& scriptsDir,
                          const SecurityConfig& config, std::string& error)
{
    if (!state) { error = "invalid Lua state"; return false; }
    std::ostringstream code;
    code << "local scripts_dir = \"" << EscapeLuaString(scriptsDir) << "\"\n";
    code << "local extra_paths = {";
    for (const auto& extra : config.allowedPaths) {
        code << "\"" << EscapeLuaString(Lower(extra)) << "\",";
    }
    code << "}\n";
    code << R"SEC(
local function normalize(p)
    return (tostring(p):gsub("\\", "/"))
end
local function check_path(path)
    if type(path) ~= "string" then return path end
    local p = normalize(path)
    local low = p:lower()
    local sd = normalize(scripts_dir):lower()
    if sd ~= "" and low:sub(1, #sd) == sd then
        if p:find("%.%.") then error("sandbox: file access denied: " .. path, 2) end
        return path
    end
    if p:match("^%a:/") or p:sub(1, 1) == "/" then
        for _, extra in ipairs(extra_paths) do
            if extra ~= "" and low:sub(1, #extra) == extra then return path end
        end
        error("sandbox: file access denied: " .. path, 2)
    end
    if p:find("^%.%.") or p:find("/%.%./") or p:find("/%.%.$") then
        error("sandbox: file access denied: " .. path, 2)
    end
    return normalize(scripts_dir) .. "/" .. p
end
if package then
    package.loaded.ffi = nil
    package.preload.ffi = function() error("sandbox: module 'ffi' is blocked", 2) end
    package.loadlib = function() error("sandbox: package.loadlib is blocked", 2) end
    local old_require = require
    local function blocked(name)
        local n = tostring(name):lower()
        return n == "ffi" or n == "socket" or n:match("^socket%.") or n == "ssl" or
            n:match("^ssl%.") or n == "mime" or n:match("^mime%.") or n == "http" or
            n:match("^http%.")
    end
    require = function(name)
        if blocked(name) then error("sandbox: module '" .. tostring(name) .. "' is blocked", 2) end
        return old_require(name)
    end
    package.loaded.socket = nil
    package.loaded.ssl = nil
    package.loaded.mime = nil
end
ffi = nil
if io then
    local old_open = io.open
    io.open = function(path, mode)
        return old_open(check_path(path), mode)
    end
    local old_lines = io.lines
    io.lines = function(path, ...)
        if path ~= nil then return old_lines(check_path(path), ...) end
        return old_lines(...)
    end
    local old_input = io.input
    io.input = function(file)
        if type(file) == "string" then return old_input(check_path(file)) end
        return old_input(file)
    end
    local old_output = io.output
    io.output = function(file)
        if type(file) == "string" then return old_output(check_path(file)) end
        return old_output(file)
    end
    io.popen = nil
end
if os then
    os.execute = nil
    local old_remove = os.remove
    os.remove = function(path) return old_remove(check_path(path)) end
    local old_rename = os.rename
    os.rename = function(from, to) return old_rename(check_path(from), check_path(to)) end
end
local old_dofile = dofile
dofile = function(path, ...)
    if path == nil then return old_dofile() end
    return old_dofile(check_path(path), ...)
end
local old_loadfile = loadfile
loadfile = function(path, ...)
    if path == nil then return old_loadfile(nil, ...) end
    return old_loadfile(check_path(path), ...)
end
if type(memory) == "table" then
    local allowed = {
        "base", "module", "valid", "read", "readBytes", "readString",
        "getint8", "getint16", "getint32", "getint64",
        "getuint8", "getuint16", "getuint32", "getuint64",
        "getfloat", "getdouble", "getpointer", "scan", "find"
    }
    local safe = {}
    for _, key in ipairs(allowed) do
        if memory[key] ~= nil then safe[key] = memory[key] end
    end
    memory = safe
end
)SEC";
    lua_settop(state, 0);
    if (luaL_loadbuffer(state, code.str().c_str(), code.str().size(), "=sandbox") != 0) {
        const char* msg = lua_tostring(state, -1);
        error = msg ? msg : "sandbox load error";
        lua_pop(state, 1);
        return false;
    }
    if (lua_pcall(state, 0, 0, 0) != 0) {
        const char* msg = lua_tostring(state, -1);
        error = msg ? msg : "sandbox apply error";
        lua_pop(state, 1);
        return false;
    }
    return true;
}

SecurityManager& SecurityManager::Instance()
{
    static SecurityManager instance;
    return instance;
}

void SecurityManager::Initialize(const std::string& scriptsDir, Logger& logger)
{
    scriptsDir_ = scriptsDir;
    logger_ = &logger;
    config_ = SecurityConfig();
    config_.Load(scriptsDir);
    if (logger_) {
        logger_->Info(std::string("Security: mode=") + (config_.sandboxMode ? "sandbox" : "standard") +
                      (config_.HasPublicKey() ? ", RSA signatures enabled" : ", RSA public key not configured") +
                      (config_.aiBridgeToken.empty() ? ", AI bridge auth disabled" : ", AI bridge token enabled"));
    }
}

bool SecurityManager::IsSigned(const std::string& path) const
{
    if (!config_.HasPublicKey()) return false;
    std::string detail;
    return ScriptSignatureVerifier::VerifyRsaFile(path, config_, detail);
}

bool SecurityManager::IsTrusted(const std::string& path) const
{
    if (IsSigned(path)) return true;
    return config_.IsTrustedName(BaseName(path));
}

void SecurityManager::InspectScript(const std::string& path, const std::string& filename,
                                    const std::string& displayName)
{
    if (!logger_) return;
    bool signedOk = false;
    std::string detail;
    if (config_.HasPublicKey()) signedOk = ScriptSignatureVerifier::VerifyRsaFile(path, config_, detail);
    bool trustedName = config_.IsTrustedName(filename);
    if (signedOk) {
        logger_->Info("Security: [" + displayName + "] signature verified");
    } else if (config_.warnUnsigned) {
        std::string msg = "Security warning: [" + displayName + "] is unsigned";
        if (config_.HasPublicKey() && detail != "signature file missing") msg += " (" + detail + ")";
        if (trustedName) msg += " [trusted list]";
        if (config_.sandboxMode && !trustedName && !signedOk) msg += " — sandboxed";
        logger_->Warning(msg);
    }
    bool bytecode = false;
    std::vector<std::string> dangerous = DangerousApiScanner::ScanFile(path, bytecode);
    if (!dangerous.empty() && !signedOk) {
        std::string list;
        for (size_t i = 0; i < dangerous.size(); ++i) {
            if (i) list += ", ";
            list += dangerous[i];
        }
        logger_->Warning("Security warning: [" + displayName + "] dangerous APIs: " + list);
    }
}

bool SecurityManager::ApplySandboxIfNeeded(lua_State* state, const std::string& path,
                                           const std::string& filename)
{
    if (!config_.sandboxMode) return true;
    if (IsSigned(path) || config_.IsTrustedName(filename)) return true;
    std::string error;
    if (!ScriptSandbox::Apply(state, scriptsDir_, config_, error)) {
        if (logger_) logger_->Error("Security: sandbox failed for [" + filename + "]: " + error);
        return false;
    }
    if (logger_) logger_->Info("Security: sandbox applied to [" + filename + "]");
    return true;
}

bool SecurityManager::IsAiAuthorized(const std::string& headersLower, const std::string& query) const
{
    if (config_.aiBridgeToken.empty()) return true;
    std::string expected = config_.aiBridgeToken;
    std::string headerNeedle = "authorization: bearer ";
    size_t pos = headersLower.find(headerNeedle);
    if (pos != std::string::npos) {
        size_t start = pos + headerNeedle.size();
        size_t end = headersLower.find("\r\n", start);
        std::string token = Trim(headersLower.substr(start, end == std::string::npos ? std::string::npos : end - start));
        if (token == Lower(expected)) return true;
        // tokens are case-sensitive; compare raw extracted value too
    }
    // Check x-auth-token header
    size_t xpos = headersLower.find("x-auth-token:");
    if (xpos != std::string::npos) {
        size_t start = xpos + 13;
        size_t end = headersLower.find("\r\n", start);
        std::string token = Trim(headersLower.substr(start, end == std::string::npos ? std::string::npos : end - start));
        if (token == expected || Lower(token) == Lower(expected)) return true;
    }
    // Query string token=... (accept raw comparison)
    size_t qpos = query.find("token=");
    if (qpos != std::string::npos) {
        size_t start = qpos + 6;
        size_t end = query.find('&', start);
        std::string token = query.substr(start, end == std::string::npos ? std::string::npos : end - start);
        if (token == expected) return true;
    }
    return false;
}

} // namespace moonloader
