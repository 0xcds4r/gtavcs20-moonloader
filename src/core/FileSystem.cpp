#include "FileSystem.hpp"

#include <windows.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <sstream>

namespace moonloader::fs {

std::string ToLower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

bool EqualsIgnoreCase(const std::string& a, const std::string& b)
{
    return _stricmp(a.c_str(), b.c_str()) == 0;
}

bool Exists(const std::string& path)
{
    if (path.empty()) return false;
    DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES;
}

bool IsDirectory(const std::string& path)
{
    if (path.empty()) return false;
    DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool ReadTextFile(const std::string& path, std::string& content, std::string& error,
                  size_t maxSize)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "cannot open file: " + path;
        return false;
    }
    input.seekg(0, std::ios::end);
    std::streamoff size = input.tellg();
    if (size < 0) {
        error = "cannot determine file size: " + path;
        return false;
    }
    if (static_cast<size_t>(size) > maxSize) {
        error = "file is too large to edit (" + std::to_string(size) + " bytes)";
        return false;
    }
    input.seekg(0, std::ios::beg);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    if (input.bad()) {
        error = "failed to read file: " + path;
        return false;
    }
    content = buffer.str();
    return true;
}

bool WriteTextFile(const std::string& path, const std::string& content, std::string& error)
{
    if (!EnsureParentDirectory(path)) {
        error = "cannot create parent directory for " + path;
        return false;
    }
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        error = "cannot open file for writing: " + path;
        return false;
    }
    output.write(content.data(), static_cast<std::streamsize>(content.size()));
    output.flush();
    if (!output.good()) {
        error = "failed to write file: " + path;
        return false;
    }
    return true;
}

bool EnsureParentDirectory(const std::string& filePath)
{
    std::string dir = ParentDirectory(filePath);
    if (dir.empty()) return true;
    if (IsDirectory(dir)) return true;

    size_t position = 0;
    if (dir.size() >= 2 && dir[1] == ':') position = 2;
    while (position <= dir.size()) {
        size_t slash = dir.find_first_of("\\/", position);
        std::string current = (slash == std::string::npos) ? dir : dir.substr(0, slash);
        if (!current.empty() && !IsDirectory(current)) {
            if (!CreateDirectoryA(current.c_str(), nullptr) &&
                GetLastError() != ERROR_ALREADY_EXISTS) {
                return false;
            }
        }
        if (slash == std::string::npos) break;
        position = slash + 1;
    }
    return IsDirectory(dir);
}

void ScanFiles(const std::string& root, std::vector<FileEntry>& out, const std::string& relative)
{
    std::string directory = relative.empty() ? root : (root + "\\" + relative);
    std::string pattern = directory + "\\*";
    WIN32_FIND_DATAA data{};
    HANDLE find = FindFirstFileA(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        if (std::strcmp(data.cFileName, ".") == 0 || std::strcmp(data.cFileName, "..") == 0)
            continue;
        std::string childRelative = relative.empty() ? data.cFileName
                                                     : (relative + "\\" + data.cFileName);
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            ScanFiles(root, out, childRelative);
        } else {
            FileEntry entry;
            entry.fullPath = root + "\\" + childRelative;
            entry.relativePath = childRelative;
            ULARGE_INTEGER fileSize;
            fileSize.LowPart = data.nFileSizeLow;
            fileSize.HighPart = data.nFileSizeHigh;
            entry.size = fileSize.QuadPart;
            ULARGE_INTEGER modified;
            modified.LowPart = data.ftLastWriteTime.dwLowDateTime;
            modified.HighPart = data.ftLastWriteTime.dwHighDateTime;
            entry.modified = modified.QuadPart;
            out.push_back(std::move(entry));
        }
    } while (FindNextFileA(find, &data));
    FindClose(find);
}

std::string BaseName(const std::string& path)
{
    size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string ParentDirectory(const std::string& path)
{
    std::string trimmed = path;
    while (!trimmed.empty() && (trimmed.back() == '\\' || trimmed.back() == '/')) trimmed.pop_back();
    size_t slash = trimmed.find_last_of("\\/");
    if (slash == std::string::npos) return {};
    return trimmed.substr(0, slash);
}

std::string StripExtension(const std::string& filename)
{
    size_t dot = filename.find_last_of('.');
    return dot == std::string::npos ? filename : filename.substr(0, dot);
}

std::string MakeRelative(const std::string& root, const std::string& path)
{
    if (root.empty()) return path;
    std::string prefix = root;
    if (!prefix.empty() && prefix.back() != '\\' && prefix.back() != '/') prefix += '\\';
    if (path.size() >= prefix.size() &&
        _strnicmp(path.c_str(), prefix.c_str(), prefix.size()) == 0) {
        return path.substr(prefix.size());
    }
    return path;
}

} // namespace moonloader::fs
