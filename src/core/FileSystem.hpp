#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace moonloader::fs {

struct FileEntry {
    std::string fullPath;
    std::string relativePath;
    uint64_t size = 0;
    uint64_t modified = 0;
};

std::string ToLower(std::string value);
bool EqualsIgnoreCase(const std::string& a, const std::string& b);
bool Exists(const std::string& path);
bool IsDirectory(const std::string& path);
bool ReadTextFile(const std::string& path, std::string& content, std::string& error,
                  size_t maxSize = 4 * 1024 * 1024);
bool WriteTextFile(const std::string& path, const std::string& content, std::string& error);
bool EnsureParentDirectory(const std::string& filePath);
void ScanFiles(const std::string& root, std::vector<FileEntry>& out,
               const std::string& relative = {});
std::string BaseName(const std::string& path);
std::string ParentDirectory(const std::string& path);
std::string StripExtension(const std::string& filename);
std::string MakeRelative(const std::string& root, const std::string& path);

} // namespace moonloader::fs
