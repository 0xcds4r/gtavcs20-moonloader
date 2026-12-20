#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct lua_State;

namespace moonloader {

class Logger;

class SecurityConfig {
public:
    bool sandboxMode = false;
    bool warnUnsigned = true;
    std::vector<std::string> trustedScripts;
    std::vector<std::string> allowedPaths;
    std::string rsaModulusHex;
    std::string rsaExponentHex;
    std::string aiBridgeToken;

    bool Load(const std::string& scriptsDir);
    bool IsTrustedName(const std::string& filename) const;
    bool HasPublicKey() const { return !rsaModulusHex.empty() && !rsaExponentHex.empty(); }
};

class ScriptSignatureVerifier {
public:
    static bool VerifyRsaFile(const std::string& scriptPath, const SecurityConfig& config,
                              std::string& detail);
    static bool Base64Decode(const std::string& input, std::vector<uint8_t>& output);
    static std::vector<uint8_t> HexDecode(const std::string& hex);
};

class DangerousApiScanner {
public:
    static std::vector<std::string> ScanFile(const std::string& path, bool& bytecode);
};

class ScriptSandbox {
public:
    static bool Apply(lua_State* state, const std::string& scriptsDir,
                      const SecurityConfig& config, std::string& error);
};

class SecurityManager {
public:
    static SecurityManager& Instance();

    void Initialize(const std::string& scriptsDir, Logger& logger);
    const SecurityConfig& Config() const { return config_; }
    const std::string& ScriptsDir() const { return scriptsDir_; }

    bool IsSigned(const std::string& path) const;
    bool IsTrusted(const std::string& path) const;
    void InspectScript(const std::string& path, const std::string& filename,
                       const std::string& displayName);
    bool ApplySandboxIfNeeded(lua_State* state, const std::string& path,
                              const std::string& filename);
    bool IsAiAuthorized(const std::string& headersLower, const std::string& query) const;

private:
    SecurityManager() = default;

    SecurityConfig config_;
    std::string scriptsDir_;
    Logger* logger_ = nullptr;
};

} // namespace moonloader
