#include "CodeEditor.hpp"

#include "core/FileSystem.hpp"
#include "ui/ImGuiLayer.hpp"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
}

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace moonloader {

namespace {

constexpr uint32_t kColBg = 0x0c0916;
constexpr uint32_t kColPane = 0x130f20;
constexpr uint32_t kColRaise = 0x1c1633;
constexpr uint32_t kColLine = 0x2b2347;
constexpr uint32_t kColText = 0xece8f8;
constexpr uint32_t kColDim = 0x8c82ab;
constexpr uint32_t kColPink = 0xff5c93;
constexpr uint32_t kColTeal = 0x35e0c8;
constexpr uint32_t kColAmber = 0xffb454;
constexpr uint32_t kColRed = 0xff5468;
constexpr uint32_t kColBlue = 0x9aa3c7;
constexpr uint32_t kColMuted = 0x7a709e;
constexpr uint32_t kColGreen = 0x5ee6a0;

ImVec4 Col(uint32_t rgb, float alpha = 1.0f)
{
    return ImVec4(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f,
                  (rgb & 0xFF) / 255.0f, alpha);
}

ImU32 U32(uint32_t rgb, float alpha = 1.0f)
{
    return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF,
                    static_cast<int>(alpha * 255.0f));
}

uint32_t TokenColor(CodeEditor::TokenType type)
{
    switch (type) {
    case CodeEditor::TokenType::Keyword: return kColPink;
    case CodeEditor::TokenType::String: return kColGreen;
    case CodeEditor::TokenType::Number: return kColAmber;
    case CodeEditor::TokenType::Comment: return kColMuted;
    case CodeEditor::TokenType::Builtin: return kColBlue;
    case CodeEditor::TokenType::Operator: return 0xcbb8ff;
    default: return kColText;
    }
}

bool IsIdentStart(char c)
{
    return std::isalpha(static_cast<unsigned char>(c)) || c == '_' || static_cast<unsigned char>(c) >= 0x80;
}

bool IsIdentChar(char c)
{
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || static_cast<unsigned char>(c) >= 0x80;
}

bool IsKeyword(const std::string& word)
{
    static const char* kWords[] = {
        "and", "break", "do", "else", "elseif", "end", "false", "for", "function",
        "goto", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then",
        "true", "until", "while"
    };
    for (const char* w : kWords) if (word == w) return true;
    return false;
}

bool IsBuiltin(const std::string& word)
{
    static const char* kBuiltins[] = {
        "wait", "print", "getPlayerPos", "getPlayerPed", "isPlayerPlaying", "isKeyDown",
        "getTickCount", "thisScript", "reloadScripts", "addEventHandler", "removeEventHandler",
        "script", "script_name", "script_author", "script_authors", "script_version",
        "script_version_number", "script_description", "script_dependencies", "script_moonloader",
        "script_url", "script_properties", "lua_thread", "inicfg", "memory", "game", "console",
        "imgui", "scm", "start_new_script", "call", "call_not", "create_object", "create_car",
        "set_car_heading", "delete_car", "get_car_coordinates", "request_model",
        "load_all_models_now", "game", "require", "ffi", "jit", "bit", "tostring", "tonumber",
        "string", "table", "math", "os", "io", "pairs", "ipairs", "type", "select", "pcall"
    };
    for (const char* w : kBuiltins) if (word == w) return true;
    return false;
}

std::string TrimRight(const std::string& s)
{
    size_t end = s.find_last_not_of(" \t\r\n");
    return end == std::string::npos ? std::string() : s.substr(0, end + 1);
}

std::string TrimLeft(const std::string& s)
{
    size_t start = s.find_first_not_of(" \t\r\n");
    return start == std::string::npos ? std::string() : s.substr(start);
}

std::string LeadingIndent(const std::string& line)
{
    size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    return line.substr(0, i);
}

bool EndsWithWord(const std::string& text, const char* word)
{
    std::string trimmed = TrimRight(text);
    size_t len = std::strlen(word);
    if (trimmed.size() < len) return false;
    if (trimmed.compare(trimmed.size() - len, len, word) != 0) return false;
    if (trimmed.size() == len) return true;
    char before = trimmed[trimmed.size() - len - 1];
    return !IsIdentChar(before);
}

bool StartsWithWord(const std::string& text, const char* word)
{
    std::string trimmed = TrimLeft(text);
    size_t len = std::strlen(word);
    if (trimmed.size() < len) return false;
    if (trimmed.compare(0, len, word) != 0) return false;
    if (trimmed.size() == len) return true;
    return !IsIdentChar(trimmed[len]);
}

char MatchingCloser(char open)
{
    switch (open) {
    case '(': return ')';
    case '[': return ']';
    case '{': return '}';
    default: return 0;
    }
}

char MatchingOpener(char close)
{
    switch (close) {
    case ')': return '(';
    case ']': return '[';
    case '}': return '{';
    default: return 0;
    }
}

std::string NormalizeNewlines(const std::string& input)
{
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '\r' && i + 1 < input.size() && input[i + 1] == '\n') continue;
        if (input[i] == '\r') { out.push_back('\n'); continue; }
        out.push_back(input[i]);
    }
    return out;
}

std::string ExpandTabs(const std::string& input)
{
    std::string out;
    out.reserve(input.size() + 32);
    int column = 0;
    for (char c : input) {
        if (c == '\n') { out.push_back(c); column = 0; }
        else if (c == '\t') {
            int spaces = 4 - (column % 4);
            out.append(static_cast<size_t>(spaces), ' ');
            column += spaces;
        } else {
            out.push_back(c);
            ++column;
        }
    }
    return out;
}

void AppendUtf8(std::string& out, unsigned int cp)
{
    if (cp <= 0x7F) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

int PrevUtf8Pos(const std::string& text, int pos)
{
    if (pos <= 0) return 0;
    int p = pos - 1;
    while (p > 0 && (static_cast<unsigned char>(text[p]) & 0xC0) == 0x80) --p;
    return p;
}

int NextUtf8Pos(const std::string& text, int pos)
{
    if (pos >= static_cast<int>(text.size())) return static_cast<int>(text.size());
    int p = pos + 1;
    while (p < static_cast<int>(text.size()) && (static_cast<unsigned char>(text[p]) & 0xC0) == 0x80) ++p;
    return p;
}

const char* kCompletionApi[] = {
    "wait", "print", "getPlayerPos", "getPlayerPed", "isPlayerPlaying", "isKeyDown",
    "getTickCount", "thisScript", "reloadScripts", "addEventHandler", "removeEventHandler",
    "script", "script_name", "script_author", "script_authors", "script_version",
    "script_version_number", "script_description", "script_dependencies", "script_moonloader",
    "script_url", "script_properties", "lua_thread", "inicfg", "memory", "game", "console",
    "imgui", "scm", "start_new_script", "call", "call_not", "create_object", "create_car",
    "set_car_heading", "delete_car", "get_car_coordinates", "request_model",
    "load_all_models_now", "require", "ffi", "jit", "bit"
};

} // namespace

CodeEditor::CodeEditor(std::string fullPath, std::string relativePath, std::string content,
                       bool crlf, std::string draftPath)
    : fullPath_(std::move(fullPath)), relativePath_(std::move(relativePath)),
      draftPath_(std::move(draftPath)), crlf_(crlf)
{
    text_ = ExpandTabs(NormalizeNewlines(content));
    savedText_ = text_;
    RebuildLines();
    ValidateSyntax();
}

std::string CodeEditor::FileName() const
{
    return fs::BaseName(fullPath_);
}

int CodeEditor::LineLength(int line) const
{
    if (line < 0 || line >= LineCount()) return 0;
    int start = lineStarts_[line];
    int end = (line + 1 < LineCount()) ? lineStarts_[line + 1] - 1 : static_cast<int>(text_.size());
    return std::max(end - start, 0);
}

int CodeEditor::OffsetOf(int line, int col) const
{
    if (line < 0) return 0;
    if (line >= LineCount()) return static_cast<int>(text_.size());
    int len = LineLength(line);
    col = std::clamp(col, 0, len);
    return lineStarts_[line] + col;
}

void CodeEditor::PosOf(int offset, int& line, int& col) const
{
    offset = std::clamp(offset, 0, static_cast<int>(text_.size()));
    auto it = std::upper_bound(lineStarts_.begin(), lineStarts_.end(), offset);
    int index = static_cast<int>(it - lineStarts_.begin()) - 1;
    if (index < 0) index = 0;
    if (index >= LineCount()) index = LineCount() - 1;
    line = index;
    col = offset - lineStarts_[index];
}

void CodeEditor::RebuildLines()
{
    lineStarts_.clear();
    lineStarts_.push_back(0);
    for (int i = 0; i < static_cast<int>(text_.size()); ++i) {
        if (text_[i] == '\n') lineStarts_.push_back(i + 1);
    }
    lines_.resize(lineStarts_.size());
    lineTokens_.resize(lineStarts_.size());
    for (int i = 0; i < LineCount(); ++i) {
        int start = lineStarts_[i];
        int len = LineLength(i);
        lines_[i].startOffset = start;
        lines_[i].length = len;
        int indent = 0;
        for (int c = 0; c < len; ++c) {
            char ch = text_[start + c];
            if (ch == ' ') ++indent;
            else if (ch == '\t') indent += 4 - (indent % 4);
            else break;
        }
        lines_[i].indentWidth = indent;
    }
    ClampCursor();
    tokensDirty_ = true;
    searchDirty_ = true;
}

void CodeEditor::RebuildTokens()
{
    lineTokens_.assign(LineCount(), {});
    bool inBlockComment = false;
    int longStringLevel = 0;
    int longCommentLevel = 0;

    for (int lineNo = 0; lineNo < LineCount(); ++lineNo) {
        int start = lineStarts_[lineNo];
        int len = LineLength(lineNo);
        std::vector<Token>& tokens = lineTokens_[lineNo];
        int pos = 0;

        if (inBlockComment) {
            int level = longCommentLevel;
            int endPos = -1;
            for (int i = 0; i < len; ++i) {
                if (text_[start + i] == ']') {
                    int eq = 0;
                    while (i + 1 + eq < len && text_[start + i + 1 + eq] == '=') ++eq;
                    if (eq == level && i + 1 + eq < len && text_[start + i + 1 + eq] == ']') {
                        endPos = i + 2 + eq;
                        break;
                    }
                }
            }
            if (endPos < 0) {
                tokens.push_back({0, len, TokenType::Comment});
                continue;
            }
            tokens.push_back({0, endPos, TokenType::Comment});
            pos = endPos;
            inBlockComment = false;
            longCommentLevel = 0;
        }

        if (longStringLevel > 0) {
            int level = longStringLevel;
            int endPos = -1;
            for (int i = 0; i < len; ++i) {
                if (text_[start + i] == ']') {
                    int eq = 0;
                    while (i + 1 + eq < len && text_[start + i + 1 + eq] == '=') ++eq;
                    if (eq == level && i + 1 + eq < len && text_[start + i + 1 + eq] == ']') {
                        endPos = i + 2 + eq;
                        break;
                    }
                }
            }
            if (endPos < 0) {
                tokens.push_back({0, len, TokenType::String});
                continue;
            }
            tokens.push_back({0, endPos, TokenType::String});
            pos = endPos;
            longStringLevel = 0;
        }

        while (pos < len) {
            char c = text_[start + pos];
            if (c == ' ' || c == '\t') { ++pos; continue; }
            if (c == '-' && pos + 1 < len && text_[start + pos + 1] == '-') {
                int commentStart = pos;
                int q = pos + 2;
                if (q < len && text_[start + q] == '[') {
                    int eq = 0;
                    while (q + 1 + eq < len && text_[start + q + 1 + eq] == '=') ++eq;
                    if (q + 1 + eq < len && text_[start + q + 1 + eq] == '[') {
                        int level = eq;
                        int closeStart = q + 2 + eq;
                        int endPos = -1;
                        for (int i = closeStart; i < len; ++i) {
                            if (text_[start + i] == ']') {
                                int e2 = 0;
                                while (i + 1 + e2 < len && text_[start + i + 1 + e2] == '=') ++e2;
                                if (e2 == level && i + 1 + e2 < len && text_[start + i + 1 + e2] == ']') {
                                    endPos = i + 2 + e2;
                                    break;
                                }
                            }
                        }
                        if (endPos < 0) {
                            tokens.push_back({commentStart, len - commentStart, TokenType::Comment});
                            inBlockComment = true;
                            longCommentLevel = level;
                            pos = len;
                            break;
                        }
                        tokens.push_back({commentStart, endPos - commentStart, TokenType::Comment});
                        pos = endPos;
                        continue;
                    }
                }
                tokens.push_back({commentStart, len - commentStart, TokenType::Comment});
                break;
            }
            if (c == '[') {
                int q = pos + 1;
                int eq = 0;
                while (q < len && text_[start + q] == '=') { ++eq; ++q; }
                if (q < len && text_[start + q] == '[') {
                    int level = eq;
                    int bodyStart = pos + 2 + eq;
                    int endPos = -1;
                    for (int i = bodyStart; i < len; ++i) {
                        if (text_[start + i] == ']') {
                            int e2 = 0;
                            while (i + 1 + e2 < len && text_[start + i + 1 + e2] == '=') ++e2;
                            if (e2 == level && i + 1 + e2 < len && text_[start + i + 1 + e2] == ']') {
                                endPos = i + 2 + e2;
                                break;
                            }
                        }
                    }
                    if (endPos < 0) {
                        tokens.push_back({pos, len - pos, TokenType::String});
                        longStringLevel = level;
                        pos = len;
                        break;
                    }
                    tokens.push_back({pos, endPos - pos, TokenType::String});
                    pos = endPos;
                    continue;
                }
            }
            if (c == '"' || c == '\'') {
                int quoteStart = pos;
                int q = pos + 1;
                while (q < len) {
                    if (text_[start + q] == '\\' && q + 1 < len) { q += 2; continue; }
                    if (text_[start + q] == c) { ++q; break; }
                    ++q;
                }
                tokens.push_back({quoteStart, q - quoteStart, TokenType::String});
                pos = q;
                continue;
            }
            if (std::isdigit(static_cast<unsigned char>(c)) ||
                (c == '.' && pos + 1 < len && std::isdigit(static_cast<unsigned char>(text_[start + pos + 1])))) {
                int numStart = pos;
                ++pos;
                while (pos < len) {
                    char n = text_[start + pos];
                    if (std::isalnum(static_cast<unsigned char>(n)) || n == '.' || n == '_') ++pos;
                    else if ((n == '+' || n == '-') && pos > numStart &&
                             (text_[start + pos - 1] == 'e' || text_[start + pos - 1] == 'E' ||
                              text_[start + pos - 1] == 'p' || text_[start + pos - 1] == 'P')) ++pos;
                    else break;
                }
                tokens.push_back({numStart, pos - numStart, TokenType::Number});
                continue;
            }
            if (IsIdentStart(c)) {
                int idStart = pos;
                ++pos;
                while (pos < len && IsIdentChar(text_[start + pos])) ++pos;
                std::string word = text_.substr(start + idStart, pos - idStart);
                TokenType type = TokenType::Plain;
                if (IsKeyword(word)) type = TokenType::Keyword;
                else if (IsBuiltin(word)) type = TokenType::Builtin;
                tokens.push_back({idStart, pos - idStart, type});
                continue;
            }
            const char* ops = "+-*/%^#=~<>(){}[];:,.&|";
            if (std::strchr(ops, c)) {
                int opStart = pos;
                int opLen = 1;
                if (pos + 1 < len) {
                    char n = text_[start + pos + 1];
                    std::string two = std::string(1, c) + n;
                    if (two == "==" || two == "~=" || two == "<=" || two == ">=" || two == ".." || two == "::") opLen = 2;
                }
                tokens.push_back({opStart, opLen, TokenType::Operator});
                pos += opLen;
                continue;
            }
            ++pos;
        }
    }
    tokensDirty_ = false;
}

void CodeEditor::ClampCursor()
{
    cursorLine_ = std::clamp(cursorLine_, 0, std::max(LineCount() - 1, 0));
    cursorCol_ = std::clamp(cursorCol_, 0, LineLength(cursorLine_));
    anchorLine_ = std::clamp(anchorLine_, 0, std::max(LineCount() - 1, 0));
    anchorCol_ = std::clamp(anchorCol_, 0, LineLength(anchorLine_));
}

void CodeEditor::UpdateDirty()
{
    bool nowDirty = text_ != savedText_;
    dirty_ = nowDirty;
}

void CodeEditor::PushUndo(bool coalesce)
{
    uint64_t now = GetTickCount64();
    if (coalesce && !undoStack_.empty() && now - lastEditTick_ < 700) {
        lastEditTick_ = now;
        redoStack_.clear();
        return;
    }
    undoStack_.push_back({text_, cursorLine_, cursorCol_, anchorLine_, anchorCol_});
    if (undoStack_.size() > kMaxUndo) undoStack_.erase(undoStack_.begin());
    redoStack_.clear();
    lastEditTick_ = now;
}

void CodeEditor::RestoreSnapshot(const Snapshot& snapshot)
{
    text_ = snapshot.text;
    cursorLine_ = snapshot.cursorLine;
    cursorCol_ = snapshot.cursorCol;
    anchorLine_ = snapshot.anchorLine;
    anchorCol_ = snapshot.anchorCol;
    desiredCol_ = -1;
    RebuildLines();
    ClampCursor();
    UpdateDirty();
    validationDirty_ = true;
    validateAtTick_ = GetTickCount64() + 80;
    searchDirty_ = true;
    CloseCompletions();
    scrollToCursor_ = true;
}

int CodeEditor::SelStart() const
{
    int a = OffsetOf(anchorLine_, anchorCol_);
    int b = OffsetOf(cursorLine_, cursorCol_);
    return std::min(a, b);
}

int CodeEditor::SelEnd() const
{
    int a = OffsetOf(anchorLine_, anchorCol_);
    int b = OffsetOf(cursorLine_, cursorCol_);
    return std::max(a, b);
}

int CodeEditor::SelectionLength() const
{
    return SelEnd() - SelStart();
}

std::string CodeEditor::SelectedText() const
{
    if (!HasSelection()) return {};
    return text_.substr(static_cast<size_t>(SelStart()), static_cast<size_t>(SelEnd() - SelStart()));
}

void CodeEditor::EditText(int start, int end, const std::string& replacement, bool coalesce)
{
    int maxOffset = static_cast<int>(text_.size());
    start = std::clamp(start, 0, maxOffset);
    end = std::clamp(end, start, maxOffset);
    PushUndo(coalesce);
    text_.replace(static_cast<size_t>(start), static_cast<size_t>(end - start), replacement);
    int newPos = start + static_cast<int>(replacement.size());
    RebuildLines();
    PosOf(newPos, cursorLine_, cursorCol_);
    anchorLine_ = cursorLine_;
    anchorCol_ = cursorCol_;
    desiredCol_ = -1;
    ClampCursor();
    UpdateDirty();
    validationDirty_ = true;
    validateAtTick_ = GetTickCount64() + 250;
    searchDirty_ = true;
    CloseCompletions();
    scrollToCursor_ = true;
}

void CodeEditor::MoveCursor(int line, int col, bool extend)
{
    line = std::clamp(line, 0, std::max(LineCount() - 1, 0));
    col = std::clamp(col, 0, LineLength(line));
    if (!extend) {
        anchorLine_ = line;
        anchorCol_ = col;
    }
    cursorLine_ = line;
    cursorCol_ = col;
    desiredCol_ = -1;
    CloseCompletions();
    scrollToCursor_ = true;
}

void CodeEditor::MoveCursorOffset(int offset, bool extend)
{
    int line = 0, col = 0;
    PosOf(offset, line, col);
    MoveCursor(line, col, extend);
}

void CodeEditor::DeleteSelection()
{
    if (!HasSelection()) return;
    EditText(SelStart(), SelEnd(), "", false);
}

void CodeEditor::InsertText(const std::string& value)
{
    std::string clean = NormalizeNewlines(value);
    if (clean.empty()) return;
    if (HasSelection()) EditText(SelStart(), SelEnd(), clean, false);
    else EditText(OffsetOf(cursorLine_, cursorCol_), OffsetOf(cursorLine_, cursorCol_), clean, false);
}

void CodeEditor::InsertTypedChar(const std::string& utf8)
{
    if (utf8.empty()) return;
    int pos = HasSelection() ? SelStart() : OffsetOf(cursorLine_, cursorCol_);
    if (HasSelection()) {
        int end = SelEnd();
        char open = utf8[0];
        char close = 0;
        if (open == '(') close = ')';
        else if (open == '[') close = ']';
        else if (open == '{') close = '}';
        else if (open == '"' || open == '\'') close = open;
        if (close) {
            std::string selected = SelectedText();
            std::string replacement = utf8 + selected + std::string(1, close);
            PushUndo(false);
            text_.replace(static_cast<size_t>(pos), static_cast<size_t>(end - pos), replacement);
            RebuildLines();
            MoveCursorOffset(pos + static_cast<int>(utf8.size()) + static_cast<int>(selected.size()), false);
            UpdateDirty();
            validationDirty_ = true;
            validateAtTick_ = GetTickCount64() + 250;
            searchDirty_ = true;
            return;
        }
        EditText(pos, end, utf8, true);
        return;
    }

    if (pos < static_cast<int>(text_.size())) {
        char next = text_[pos];
        if ((utf8 == ")" || utf8 == "]" || utf8 == "}" || utf8 == "\"" || utf8 == "'") &&
            next == utf8[0]) {
            MoveCursorOffset(pos + 1, false);
            return;
        }
    }
    char c = utf8[0];
    char closer = 0;
    if (c == '(') closer = ')';
    else if (c == '[') closer = ']';
    else if (c == '{') closer = '}';
    else if (c == '"' || c == '\'') closer = c;
    if (closer) {
        PushUndo(true);
        std::string pair = utf8 + std::string(1, closer);
        text_.insert(static_cast<size_t>(pos), pair);
        RebuildLines();
        MoveCursorOffset(pos + static_cast<int>(utf8.size()), false);
        UpdateDirty();
        validationDirty_ = true;
        validateAtTick_ = GetTickCount64() + 250;
        searchDirty_ = true;
    } else {
        EditText(pos, pos, utf8, true);
    }
}

void CodeEditor::InsertNewline()
{
    if (HasSelection()) DeleteSelection();
    int pos = OffsetOf(cursorLine_, cursorCol_);
    std::string line = text_.substr(static_cast<size_t>(lineStarts_[cursorLine_]),
                                    static_cast<size_t>(LineLength(cursorLine_)));
    int col = std::clamp(cursorCol_, 0, static_cast<int>(line.size()));
    std::string before = line.substr(0, col);
    std::string after = line.substr(col);
    std::string indent = LeadingIndent(line);
    if (TrimLeft(before).empty() && before.size() > indent.size()) indent = before;

    char prev = col > 0 ? line[col - 1] : 0;
    char next = col < static_cast<int>(line.size()) ? line[col] : 0;
    if (MatchingCloser(prev) && MatchingCloser(prev) == next) {
        std::string replacement = "\n" + indent + "    \n" + indent;
        EditText(pos, pos, replacement, false);
        MoveCursorOffset(pos + 1 + static_cast<int>(indent.size()) + 4, false);
        return;
    }

    std::string trimmedBefore = TrimRight(before);
    bool extraIndent = false;
    if (!trimmedBefore.empty()) {
        char last = trimmedBefore.back();
        if (last == '{' || last == '(' || last == '[') extraIndent = true;
        if (EndsWithWord(trimmedBefore, "then") || EndsWithWord(trimmedBefore, "do") ||
            EndsWithWord(trimmedBefore, "else") || EndsWithWord(trimmedBefore, "repeat") ||
            EndsWithWord(trimmedBefore, "function")) extraIndent = true;
        if (StartsWithWord(trimmedBefore, "function") || StartsWithWord(trimmedBefore, "local function"))
            extraIndent = true;
    }
    std::string nextTrim = TrimLeft(after);
    bool closesNext = StartsWithWord(nextTrim, "end") || StartsWithWord(nextTrim, "else") ||
                      StartsWithWord(nextTrim, "elseif") || StartsWithWord(nextTrim, "until") ||
                      (!nextTrim.empty() && (nextTrim[0] == ')' || nextTrim[0] == ']' || nextTrim[0] == '}'));
    std::string innerIndent = indent + (extraIndent ? "    " : "");
    if (extraIndent && closesNext) {
        std::string replacement = "\n" + innerIndent + "\n" + indent;
        EditText(pos, pos, replacement, false);
        MoveCursorOffset(pos + 1 + static_cast<int>(innerIndent.size()), false);
    } else {
        std::string replacement = "\n" + innerIndent;
        EditText(pos, pos, replacement, false);
        MoveCursorOffset(pos + static_cast<int>(replacement.size()), false);
    }
}

void CodeEditor::Backspace()
{
    if (HasSelection()) { DeleteSelection(); return; }
    int pos = OffsetOf(cursorLine_, cursorCol_);
    if (pos <= 0) return;
    int prev = PrevUtf8Pos(text_, pos);
    if (text_[prev] == '(' || text_[prev] == '[' || text_[prev] == '{' ||
        text_[prev] == '"' || text_[prev] == '\'') {
        char closer = text_[prev] == '(' ? ')' : text_[prev] == '[' ? ']' :
                      text_[prev] == '{' ? '}' : text_[prev];
        if (pos < static_cast<int>(text_.size()) && text_[pos] == closer) {
            EditText(prev, pos + 1, "", false);
            return;
        }
    }
    EditText(prev, pos, "", false);
}

void CodeEditor::DeleteForward()
{
    if (HasSelection()) { DeleteSelection(); return; }
    int pos = OffsetOf(cursorLine_, cursorCol_);
    if (pos >= static_cast<int>(text_.size())) return;
    int next = NextUtf8Pos(text_, pos);
    EditText(pos, next, "", false);
}

void CodeEditor::CopySelection(bool cut)
{
    if (!HasSelection()) return;
    std::string selected = SelectedText();
    ImGui::SetClipboardText(selected.c_str());
    if (cut) EditText(SelStart(), SelEnd(), "", false);
}

void CodeEditor::PasteClipboard()
{
    const char* clip = ImGui::GetClipboardText();
    if (!clip || !*clip) return;
    std::string clean = NormalizeNewlines(clip);
    clean = ExpandTabs(clean);
    if (HasSelection()) EditText(SelStart(), SelEnd(), clean, false);
    else {
        int pos = OffsetOf(cursorLine_, cursorCol_);
        EditText(pos, pos, clean, false);
    }
}

void CodeEditor::Undo()
{
    if (undoStack_.empty()) return;
    redoStack_.push_back({text_, cursorLine_, cursorCol_, anchorLine_, anchorCol_});
    Snapshot snapshot = std::move(undoStack_.back());
    undoStack_.pop_back();
    RestoreSnapshot(snapshot);
}

void CodeEditor::Redo()
{
    if (redoStack_.empty()) return;
    undoStack_.push_back({text_, cursorLine_, cursorCol_, anchorLine_, anchorCol_});
    Snapshot snapshot = std::move(redoStack_.back());
    redoStack_.pop_back();
    RestoreSnapshot(snapshot);
}

void CodeEditor::IndentSelection(bool dedent)
{
    if (!HasSelection()) {
        if (!dedent) {
            int pos = OffsetOf(cursorLine_, cursorCol_);
            EditText(pos, pos, "    ", true);
            return;
        }
    }
    int startOffset = SelStart();
    int endOffset = SelEnd();
    int startLine = 0, startCol = 0, endLine = 0, endCol = 0;
    PosOf(startOffset, startLine, startCol);
    PosOf(endOffset, endLine, endCol);
    if (HasSelection() && endLine > startLine && endCol == 0) --endLine;
    if (!HasSelection()) { startLine = endLine = cursorLine_; startCol = endCol = cursorCol_; }

    int oldCursorLine = cursorLine_;
    int oldCursorCol = cursorCol_;
    int oldAnchorLine = anchorLine_;
    int oldAnchorCol = anchorCol_;

    std::vector<std::string> lineTexts;
    lineTexts.reserve(LineCount());
    for (int i = 0; i < LineCount(); ++i) {
        lineTexts.push_back(text_.substr(static_cast<size_t>(lineStarts_[i]),
                                         static_cast<size_t>(LineLength(i))));
    }
    PushUndo(false);
    for (int i = startLine; i <= endLine && i < static_cast<int>(lineTexts.size()); ++i) {
        std::string& line = lineTexts[i];
        if (!dedent) {
            line.insert(0, "    ");
        } else {
            int remove = 0;
            if (!line.empty() && line[0] == '\t') remove = 1;
            else while (remove < 4 && remove < static_cast<int>(line.size()) && line[remove] == ' ') ++remove;
            if (remove > 0) line.erase(0, static_cast<size_t>(remove));
        }
    }
    std::string rebuilt;
    for (size_t i = 0; i < lineTexts.size(); ++i) {
        if (i > 0) rebuilt.push_back('\n');
        rebuilt += lineTexts[i];
    }
    text_.swap(rebuilt);
    RebuildLines();

    auto adjustCol = [&](int line, int col) {
        if (line < startLine || line > endLine) return col;
        if (dedent) {
            return std::clamp(col - 4, 0, LineLength(line));
        }
        return col + 4;
    };
    cursorLine_ = std::clamp(oldCursorLine, 0, LineCount() - 1);
    cursorCol_ = adjustCol(oldCursorLine, oldCursorCol);
    if (dedent) {
        // Compute actual removed count by comparing with old line captured? Use new line length and col clamp.
        cursorCol_ = std::min(oldCursorCol, LineLength(cursorLine_));
    }
    anchorLine_ = std::clamp(oldAnchorLine, 0, LineCount() - 1);
    anchorCol_ = adjustCol(oldAnchorLine, oldAnchorCol);
    if (dedent) anchorCol_ = std::min(oldAnchorCol, LineLength(anchorLine_));
    ClampCursor();
    UpdateDirty();
    validationDirty_ = true;
    validateAtTick_ = GetTickCount64() + 250;
    searchDirty_ = true;
    CloseCompletions();
    scrollToCursor_ = true;
}

void CodeEditor::ToggleComment()
{
    int startLine = cursorLine_;
    int endLine = cursorLine_;
    bool hasSel = HasSelection();
    if (hasSel) {
        int a = 0, b = 0, c = 0, d = 0;
        PosOf(SelStart(), a, b);
        PosOf(SelEnd(), c, d);
        startLine = a;
        endLine = c;
        if (endLine > startLine && d == 0) --endLine;
    }
    std::vector<std::string> lineTexts;
    lineTexts.reserve(LineCount());
    for (int i = 0; i < LineCount(); ++i)
        lineTexts.push_back(text_.substr(static_cast<size_t>(lineStarts_[i]),
                                         static_cast<size_t>(LineLength(i))));
    bool allCommented = true;
    bool anyNonEmpty = false;
    for (int i = startLine; i <= endLine; ++i) {
        std::string trimmed = TrimLeft(lineTexts[i]);
        if (trimmed.empty()) continue;
        anyNonEmpty = true;
        if (trimmed.rfind("--", 0) != 0) { allCommented = false; break; }
    }
    if (!anyNonEmpty) return;
    int cursorDelta = 0;
    PushUndo(false);
    for (int i = startLine; i <= endLine; ++i) {
        std::string& line = lineTexts[i];
        if (line.empty()) continue;
        size_t indentPos = 0;
        while (indentPos < line.size() && (line[indentPos] == ' ' || line[indentPos] == '\t')) ++indentPos;
        if (allCommented) {
            if (line.compare(indentPos, 2, "--") == 0) {
                int removeCount = 2;
                if (indentPos + 2 < line.size() && line[indentPos + 2] == ' ') removeCount = 3;
                line.erase(indentPos, static_cast<size_t>(removeCount));
                if (i == cursorLine_) cursorDelta -= removeCount;
            }
        } else {
            line.insert(indentPos, "-- ");
            if (i == cursorLine_) cursorDelta += 3;
        }
    }
    std::string rebuilt;
    for (size_t i = 0; i < lineTexts.size(); ++i) {
        if (i > 0) rebuilt.push_back('\n');
        rebuilt += lineTexts[i];
    }
    text_.swap(rebuilt);
    RebuildLines();
    cursorCol_ = std::clamp(cursorCol_ + cursorDelta, 0, LineLength(cursorLine_));
    anchorCol_ = std::clamp(anchorCol_ + cursorDelta, 0, LineLength(anchorLine_));
    ClampCursor();
    UpdateDirty();
    validationDirty_ = true;
    validateAtTick_ = GetTickCount64() + 250;
    searchDirty_ = true;
    CloseCompletions();
}

void CodeEditor::UpdateSearch()
{
    if (!searchDirty_) return;
    searchDirty_ = false;
    searchMatches_.clear();
    searchIndex_ = -1;
    if (searchQuery_.empty()) return;
    std::string haystack = text_;
    std::string needle = searchQuery_;
    if (!searchCaseSensitive_) {
        for (char& c : haystack) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : needle) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    size_t pos = 0;
    while (pos <= haystack.size()) {
        size_t found = haystack.find(needle, pos);
        if (found == std::string::npos) break;
        searchMatches_.push_back({static_cast<int>(found), static_cast<int>(needle.size())});
        pos = found + std::max<size_t>(needle.size(), 1);
    }
}

void CodeEditor::SetSearch(const std::string& query, bool caseSensitive)
{
    if (query == searchQuery_ && caseSensitive == searchCaseSensitive_) return;
    searchQuery_ = query;
    searchCaseSensitive_ = caseSensitive;
    searchDirty_ = true;
    searchIndex_ = -1;
    UpdateSearch();
}

int CodeEditor::SearchMatchCount() const
{
    return static_cast<int>(searchMatches_.size());
}

bool CodeEditor::FindNext()
{
    UpdateSearch();
    if (searchMatches_.empty()) return false;
    int from = HasSelection() ? SelEnd() : OffsetOf(cursorLine_, cursorCol_);
    int best = -1;
    for (int i = 0; i < static_cast<int>(searchMatches_.size()); ++i) {
        if (searchMatches_[i].first >= from) { best = i; break; }
    }
    if (best < 0) best = 0;
    searchIndex_ = best;
    auto match = searchMatches_[static_cast<size_t>(best)];
    anchorLine_ = 0; anchorCol_ = 0;
    PosOf(match.first, anchorLine_, anchorCol_);
    cursorLine_ = 0; cursorCol_ = 0;
    PosOf(match.first + match.second, cursorLine_, cursorCol_);
    CloseCompletions();
    scrollToCursor_ = true;
    return true;
}

bool CodeEditor::FindPrev()
{
    UpdateSearch();
    if (searchMatches_.empty()) return false;
    int from = HasSelection() ? SelStart() : OffsetOf(cursorLine_, cursorCol_);
    int best = -1;
    for (int i = static_cast<int>(searchMatches_.size()) - 1; i >= 0; --i) {
        if (searchMatches_[i].first < from) { best = i; break; }
    }
    if (best < 0) best = static_cast<int>(searchMatches_.size()) - 1;
    searchIndex_ = best;
    auto match = searchMatches_[static_cast<size_t>(best)];
    PosOf(match.first, anchorLine_, anchorCol_);
    PosOf(match.first + match.second, cursorLine_, cursorCol_);
    CloseCompletions();
    scrollToCursor_ = true;
    return true;
}

void CodeEditor::SelectRange(int startOffset, int endOffset)
{
    int sl = 0, sc = 0, el = 0, ec = 0;
    PosOf(startOffset, sl, sc);
    PosOf(endOffset, el, ec);
    anchorLine_ = sl; anchorCol_ = sc;
    cursorLine_ = el; cursorCol_ = ec;
    scrollToCursor_ = true;
}

bool CodeEditor::ReplaceCurrent(const std::string& replacement)
{
    UpdateSearch();
    if (searchMatches_.empty()) return false;
    if (searchIndex_ < 0 || searchIndex_ >= static_cast<int>(searchMatches_.size())) {
        if (!FindNext()) return false;
    }
    auto match = searchMatches_[static_cast<size_t>(searchIndex_)];
    PushUndo(false);
    text_.replace(static_cast<size_t>(match.first), static_cast<size_t>(match.second), replacement);
    RebuildLines();
    UpdateDirty();
    validationDirty_ = true;
    validateAtTick_ = GetTickCount64() + 250;
    searchDirty_ = true;
    UpdateSearch();
    int nextPos = match.first + static_cast<int>(replacement.size());
    int nextIndex = -1;
    for (int i = 0; i < static_cast<int>(searchMatches_.size()); ++i) {
        if (searchMatches_[i].first >= nextPos) { nextIndex = i; break; }
    }
    if (nextIndex >= 0) {
        searchIndex_ = nextIndex;
        auto next = searchMatches_[static_cast<size_t>(nextIndex)];
        PosOf(next.first, anchorLine_, anchorCol_);
        PosOf(next.first + next.second, cursorLine_, cursorCol_);
    } else {
        searchIndex_ = -1;
        PosOf(nextPos, cursorLine_, cursorCol_);
        anchorLine_ = cursorLine_; anchorCol_ = cursorCol_;
    }
    scrollToCursor_ = true;
    return true;
}

int CodeEditor::ReplaceAll(const std::string& replacement)
{
    UpdateSearch();
    if (searchMatches_.empty()) return 0;
    PushUndo(false);
    std::string out;
    out.reserve(text_.size());
    int last = 0;
    int count = 0;
    for (const auto& match : searchMatches_) {
        out.append(text_, static_cast<size_t>(last), static_cast<size_t>(match.first - last));
        out += replacement;
        last = match.first + match.second;
        ++count;
    }
    out.append(text_, static_cast<size_t>(last), std::string::npos);
    text_.swap(out);
    RebuildLines();
    PosOf(std::min(last, static_cast<int>(text_.size())), cursorLine_, cursorCol_);
    anchorLine_ = cursorLine_; anchorCol_ = cursorCol_;
    ClampCursor();
    UpdateDirty();
    validationDirty_ = true;
    validateAtTick_ = GetTickCount64() + 250;
    searchDirty_ = true;
    UpdateSearch();
    CloseCompletions();
    scrollToCursor_ = true;
    return count;
}

void CodeEditor::UpdateCompletions(bool manual)
{
    if (!focused_ && !manual) return;
    int lineStart = lineStarts_[cursorLine_];
    std::string line = text_.substr(static_cast<size_t>(lineStart), static_cast<size_t>(LineLength(cursorLine_)));
    int col = std::clamp(cursorCol_, 0, static_cast<int>(line.size()));
    int start = col;
    while (start > 0 && IsIdentChar(line[start - 1])) --start;
    std::string prefix = line.substr(static_cast<size_t>(start), static_cast<size_t>(col - start));
    if (prefix.empty() && !manual) { CloseCompletions(); return; }
    std::string lowered = prefix;
    for (char& c : lowered) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::vector<std::string> candidates;
    for (const char* api : kCompletionApi) {
        std::string lowerApi = api;
        for (char& c : lowerApi) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (lowered.empty() || lowerApi.compare(0, lowered.size(), lowered) == 0)
            candidates.push_back(api);
    }
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    if (candidates.size() > 12) candidates.resize(12);
    if (candidates.empty()) { CloseCompletions(); return; }
    completionActive_ = true;
    completionCandidates_ = std::move(candidates);
    completionIndex_ = 0;
    completionPrefixLength_ = static_cast<int>(prefix.size());
}

void CodeEditor::AcceptCompletion()
{
    if (!completionActive_ || completionCandidates_.empty()) return;
    std::string candidate = completionCandidates_[static_cast<size_t>(completionIndex_)];
    int end = OffsetOf(cursorLine_, cursorCol_);
    int start = end - completionPrefixLength_;
    EditText(start, end, candidate, false);
    CloseCompletions();
}

void CodeEditor::HandleKeyboard()
{
    if (!focused_) return;
    ImGuiIO& io = ImGui::GetIO();
    bool ctrl = io.KeyCtrl;
    bool shift = io.KeyShift;

    if (completionActive_ && !completionCandidates_.empty()) {
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true)) {
            completionIndex_ = (completionIndex_ + static_cast<int>(completionCandidates_.size()) - 1) %
                               static_cast<int>(completionCandidates_.size());
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) {
            completionIndex_ = (completionIndex_ + 1) % static_cast<int>(completionCandidates_.size());
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Tab, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
            AcceptCompletion();
            return;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            CloseCompletions();
            return;
        }
    }

    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Space, false)) { UpdateCompletions(true); return; }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Z, true)) { if (shift) Redo(); else Undo(); return; }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Y, true)) { Redo(); return; }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_C, false)) { CopySelection(false); return; }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_X, false)) { CopySelection(true); return; }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) { PasteClipboard(); return; }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_A, false)) {
        anchorLine_ = 0; anchorCol_ = 0;
        cursorLine_ = LineCount() - 1;
        cursorCol_ = LineLength(cursorLine_);
        CloseCompletions();
        scrollToCursor_ = true;
        return;
    }
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Slash, false)) { ToggleComment(); return; }

    if (ImGui::IsKeyPressed(ImGuiKey_Tab, true)) {
        if (shift) IndentSelection(true);
        else if (HasSelection()) IndentSelection(false);
        else {
            int pos = OffsetOf(cursorLine_, cursorCol_);
            EditText(pos, pos, "    ", true);
        }
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, true)) { InsertNewline(); return; }
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, true)) { Backspace(); return; }
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, true)) { DeleteForward(); return; }

    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true)) {
        int pos = OffsetOf(cursorLine_, cursorCol_);
        if (ctrl) {
            while (pos > 0 && !IsIdentChar(text_[pos - 1])) --pos;
            while (pos > 0 && IsIdentChar(text_[pos - 1])) --pos;
        } else {
            pos = PrevUtf8Pos(text_, pos);
        }
        MoveCursorOffset(pos, shift);
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true)) {
        int pos = OffsetOf(cursorLine_, cursorCol_);
        if (ctrl) {
            while (pos < static_cast<int>(text_.size()) && !IsIdentChar(text_[pos])) ++pos;
            while (pos < static_cast<int>(text_.size()) && IsIdentChar(text_[pos])) ++pos;
        } else {
            pos = NextUtf8Pos(text_, pos);
        }
        MoveCursorOffset(pos, shift);
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true) || ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) {
        int delta = ImGui::IsKeyPressed(ImGuiKey_UpArrow, true) ? -1 : 1;
        if (desiredCol_ < 0) desiredCol_ = cursorCol_;
        int newLine = std::clamp(cursorLine_ + delta, 0, LineCount() - 1);
        int newCol = std::min(desiredCol_, LineLength(newLine));
        if (!shift) { anchorLine_ = newLine; anchorCol_ = newCol; }
        cursorLine_ = newLine;
        cursorCol_ = newCol;
        CloseCompletions();
        scrollToCursor_ = true;
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Home, false) || ImGui::IsKeyPressed(ImGuiKey_End, false)) {
        bool home = ImGui::IsKeyPressed(ImGuiKey_Home, false);
        if (ctrl) {
            int pos = home ? 0 : static_cast<int>(text_.size());
            MoveCursorOffset(pos, shift);
        } else {
            int col = home ? 0 : LineLength(cursorLine_);
            MoveCursor(cursorLine_, col, shift);
        }
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp, true) || ImGui::IsKeyPressed(ImGuiKey_PageDown, true)) {
        int delta = ImGui::IsKeyPressed(ImGuiKey_PageUp, true) ? -18 : 18;
        if (desiredCol_ < 0) desiredCol_ = cursorCol_;
        int newLine = std::clamp(cursorLine_ + delta, 0, LineCount() - 1);
        int newCol = std::min(desiredCol_, LineLength(newLine));
        if (!shift) { anchorLine_ = newLine; anchorCol_ = newCol; }
        cursorLine_ = newLine;
        cursorCol_ = newCol;
        CloseCompletions();
        scrollToCursor_ = true;
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { CloseCompletions(); return; }

    if (!ctrl && !io.KeyAlt) {
        bool anyInserted = false;
        for (ImWchar ch : io.InputQueueCharacters) {
            if (ch == 0 || ch < 32 || ch == 127) continue;
            std::string utf8;
            AppendUtf8(utf8, static_cast<unsigned int>(ch));
            InsertTypedChar(utf8);
            anyInserted = true;
            lastTypedWasIdent_ = !utf8.empty() && IsIdentChar(utf8[0]);
        }
        if (anyInserted) {
            if (lastTypedWasIdent_) UpdateCompletions(false);
            else CloseCompletions();
        }
    }
}

void CodeEditor::HandleMouse(bool hovered, const ImVec2& /*textOrigin*/, float textX, float textY,
                             float lineHeight, float charWidth, float gutterWidth)
{
    (void)gutterWidth;
    (void)charWidth;
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 mouse = io.MousePos;
    auto positionFromMouse = [&]() {
        int line = static_cast<int>(std::floor((mouse.y - textY) / lineHeight));
        line = std::clamp(line, 0, LineCount() - 1);
        int lineLen = LineLength(line);
        float target = mouse.x - textX;
        if (target <= 0.0f || lineLen == 0) return std::pair<int, int>(line, 0);
        ImFont* font = ImGui::GetFont();
        float fs = ImGui::GetFontSize();
        const char* begin = text_.data() + lineStarts_[line];
        int pos = 0;
        float acc = 0.0f;
        while (pos < lineLen) {
            int globalPos = lineStarts_[line] + pos;
            int nextGlobal = NextUtf8Pos(text_, globalPos);
            int next = std::clamp(nextGlobal - lineStarts_[line], pos + 1, lineLen);
            float w = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, begin + pos, begin + next).x;
            if (target < acc + w * 0.5f) break;
            acc += w;
            pos = next;
        }
        return std::pair<int, int>(line, std::clamp(pos, 0, lineLen));
    };

    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        auto [line, col] = positionFromMouse();
        const std::string lineText = text_.substr(static_cast<size_t>(lineStarts_[line]),
                                                   static_cast<size_t>(LineLength(line)));
        int start = std::clamp(col, 0, static_cast<int>(lineText.size()));
        int end = start;
        if (start < static_cast<int>(lineText.size()) && IsIdentChar(lineText[start])) {
            while (start > 0 && IsIdentChar(lineText[start - 1])) --start;
            while (end < static_cast<int>(lineText.size()) && IsIdentChar(lineText[end])) ++end;
        } else if (start > 0 && IsIdentChar(lineText[start - 1])) {
            --start;
            end = start + 1;
            while (start > 0 && IsIdentChar(lineText[start - 1])) --start;
            while (end < static_cast<int>(lineText.size()) && IsIdentChar(lineText[end])) ++end;
        }
        anchorLine_ = line; anchorCol_ = start;
        cursorLine_ = line; cursorCol_ = end;
        CloseCompletions();
        return;
    }

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        auto [line, col] = positionFromMouse();
        anchorLine_ = line; anchorCol_ = col;
        cursorLine_ = line; cursorCol_ = col;
        desiredCol_ = -1;
        dragging_ = true;
        CloseCompletions();
        focused_ = true;
        return;
    }
    if (dragging_) {
        if (io.MouseDown[0]) {
            auto [line, col] = positionFromMouse();
            if (line != cursorLine_ || col != cursorCol_) {
                cursorLine_ = line;
                cursorCol_ = col;
                desiredCol_ = -1;
                CloseCompletions();
                scrollToCursor_ = true;
            }
        } else {
            dragging_ = false;
        }
    }
}

void CodeEditor::EnsureCursorVisible(const ImVec2& windowPos, const ImVec2& windowSize,
                                     float textX, float textY, float lineHeight, float charWidth,
                                     float gutterWidth)
{
    float contentCursorX = (textX - (windowPos.x - ImGui::GetScrollX())) +
                           cursorCol_ * charWidth;
    float contentCursorY = (textY - (windowPos.y - ImGui::GetScrollY())) +
                           cursorLine_ * lineHeight;
    float scrollX = ImGui::GetScrollX();
    float scrollY = ImGui::GetScrollY();
    float viewW = windowSize.x;
    float viewH = windowSize.y;
    if (contentCursorX - scrollX < gutterWidth + 12.0f) {
        scrollX = std::max(contentCursorX - gutterWidth - 12.0f, 0.0f);
    } else if (contentCursorX - scrollX > viewW - 24.0f) {
        scrollX = contentCursorX - viewW + 24.0f;
    }
    if (contentCursorY - scrollY < 8.0f) {
        scrollY = std::max(contentCursorY - 8.0f, 0.0f);
    } else if (contentCursorY - scrollY + lineHeight > viewH - 8.0f) {
        scrollY = contentCursorY + lineHeight - viewH + 8.0f;
    }
    scrollX = std::max(scrollX, 0.0f);
    scrollY = std::max(scrollY, 0.0f);
    if (std::fabs(scrollX - ImGui::GetScrollX()) > 0.5f) ImGui::SetScrollX(scrollX);
    if (std::fabs(scrollY - ImGui::GetScrollY()) > 0.5f) ImGui::SetScrollY(scrollY);
    scrollToCursor_ = false;
    (void)textX; (void)textY;
}

void CodeEditor::CollectMatchMarks(std::vector<MatchMark>& marks) const
{
    marks.clear();
    if (cursorLine_ < 0 || cursorLine_ >= LineCount()) return;
    // Bracket matching around cursor.
    int offset = OffsetOf(cursorLine_, cursorCol_);
    auto tryBracket = [&](int pos) -> bool {
        if (pos < 0 || pos >= static_cast<int>(text_.size())) return false;
        char c = text_[pos];
        char match = 0;
        int dir = 0;
        if (c == '(' || c == '[' || c == '{') { match = MatchingCloser(c); dir = 1; }
        else if (c == ')' || c == ']' || c == '}') { match = MatchingOpener(c); dir = -1; }
        if (!match) return false;
        // Ensure not inside comment/string token.
        int line = 0, col = 0;
        PosOf(pos, line, col);
        for (const auto& token : lineTokens_[line]) {
            if (col >= token.start && col < token.start + token.length &&
                (token.type == TokenType::String || token.type == TokenType::Comment)) return false;
        }
        int depth = 1;
        int l = line, c2 = col;
        int p = pos;
        char open = dir > 0 ? c : match;
        char close = dir > 0 ? match : c;
        while (true) {
            p += dir;
            if (p < 0 || p >= static_cast<int>(text_.size())) return false;
            PosOf(p, l, c2);
            bool skip = false;
            for (const auto& token : lineTokens_[l]) {
                if (c2 >= token.start && c2 < token.start + token.length &&
                    (token.type == TokenType::String || token.type == TokenType::Comment)) { skip = true; break; }
            }
            if (skip) continue;
            char ch = text_[p];
            if (ch == open && dir > 0) ++depth;
            else if (ch == close && dir > 0) { --depth; if (depth == 0) { marks.push_back({line, col, 1}); marks.push_back({l, c2, 1}); return true; } }
            else if (ch == close && dir < 0) ++depth;
            else if (ch == open && dir < 0) { --depth; if (depth == 0) { marks.push_back({line, col, 1}); marks.push_back({l, c2, 1}); return true; } }
        }
    };
    if (tryBracket(offset)) return;
    if (cursorCol_ > 0 && tryBracket(offset - 1)) return;

    // Keyword block matching: pair block openers with end/until.
    struct OpenRef { int line, col, len; std::string kw; };
    std::vector<OpenRef> stack;
    std::vector<std::pair<OpenRef, OpenRef>> pairs;
    for (int line = 0; line < LineCount(); ++line) {
        bool lineHasForWhile = false;
        for (const auto& token : lineTokens_[line]) {
            if (token.type != TokenType::Keyword) continue;
            std::string kw = text_.substr(static_cast<size_t>(lineStarts_[line] + token.start),
                                          static_cast<size_t>(token.length));
            if (kw == "for" || kw == "while") lineHasForWhile = true;
            if (kw == "function" || kw == "if" || kw == "for" || kw == "while" || kw == "repeat") {
                stack.push_back({line, token.start, token.length, kw});
            } else if (kw == "do") {
                if (lineHasForWhile) lineHasForWhile = false;
                else stack.push_back({line, token.start, token.length, kw});
            } else if (kw == "end" || kw == "until") {
                if (!stack.empty()) {
                    OpenRef openRef = stack.back();
                    stack.pop_back();
                    pairs.push_back({openRef, {line, token.start, token.length, kw}});
                }
            }
        }
    }
    for (const auto& pair : pairs) {
        bool atOpen = pair.first.line == cursorLine_ &&
                      (cursorCol_ == pair.first.col || cursorCol_ == pair.first.col + pair.first.len ||
                       (cursorCol_ > pair.first.col && cursorCol_ < pair.first.col + pair.first.len));
        bool atClose = pair.second.line == cursorLine_ &&
                       (cursorCol_ == pair.second.col || cursorCol_ == pair.second.col + pair.second.len ||
                        (cursorCol_ > pair.second.col && cursorCol_ < pair.second.col + pair.second.len));
        if (atOpen || atClose) {
            marks.push_back({pair.first.line, pair.first.col, pair.first.len});
            marks.push_back({pair.second.line, pair.second.col, pair.second.len});
            return;
        }
    }
}

float CodeEditor::PrefixWidth(const char* begin, const char* end, float fontSize) const
{
    ImFont* font = ImGui::GetFont();
    if (!font) return 0.0f;
    return font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, begin, end).x;
}

void CodeEditor::Render(ImVec2 size)
{
    if (tokensDirty_) RebuildTokens();
    if (searchDirty_) UpdateSearch();
    Tick();

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Col(kColBg));
    ImGui::PushStyleColor(ImGuiCol_Border, Col(kColLine));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));

    if (ImGui::BeginChild("##code_editor_canvas", size, ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_HorizontalScrollbar)) {
        ImFont* mono = ImGuiLayer::MonospaceFont();
        ImGui::PushFont(mono ? mono : ImGui::GetFont(), fontSize_);
        ImFont* font = ImGui::GetFont();
        float fs = ImGui::GetFontSize();
        float charWidth = std::max(ImGui::CalcTextSize("M").x, 1.0f);
        float lineHeight = std::ceil(fs * 1.55f);
        const int digitCount = std::max(2, static_cast<int>(std::to_string(LineCount()).size()));
        const float gutterWidth = std::max(50.0f, digitCount * charWidth + 28.0f);
        const float padLeft = 12.0f;
        const float padTop = 10.0f;
        const float padRight = 40.0f;

        float maxLineWidth = 0.0f;
        for (int i = 0; i < LineCount(); ++i) maxLineWidth = std::max(maxLineWidth, LineLength(i) * charWidth);
        float totalWidth = gutterWidth + padLeft + maxLineWidth + padRight;
        float totalHeight = padTop * 2.0f + LineCount() * lineHeight;
        ImVec2 windowPos = ImGui::GetWindowPos();
        ImVec2 windowSize = ImGui::GetWindowSize();
        ImGui::InvisibleButton("##code_editor_input", ImVec2(totalWidth, totalHeight),
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        bool hovered = ImGui::IsItemHovered();
        bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        if (clicked) ImGui::SetWindowFocus();
        if (focusRequested_) {
            ImGui::SetWindowFocus();
            focusRequested_ = false;
        }
        focused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);

        ImGuiIO& io = ImGui::GetIO();
        if (hovered && io.KeyCtrl && io.MouseWheel != 0.0f) {
            fontSize_ = std::clamp(fontSize_ + io.MouseWheel, 11.0f, 28.0f);
            io.MouseWheel = 0.0f;
        } else if (hovered && io.KeyShift && io.MouseWheel != 0.0f) {
            ImGui::SetScrollX(std::max(ImGui::GetScrollX() - io.MouseWheel * charWidth * 4.0f, 0.0f));
            io.MouseWheel = 0.0f;
        }

        if (focused_) HandleKeyboard();
        ImVec2 origin(windowPos.x - ImGui::GetScrollX(), windowPos.y - ImGui::GetScrollY());
        float textX = origin.x + gutterWidth + padLeft;
        float textY = origin.y + padTop;
        HandleMouse(hovered, origin, textX, textY, lineHeight, charWidth, gutterWidth);
        if (scrollToCursor_) {
            // update char width/line height in case of zoom change
            lineHeight = std::ceil(fs * 1.55f);
            EnsureCursorVisible(windowPos, windowSize, textX, textY, lineHeight, charWidth, gutterWidth);
        }
        origin = ImVec2(windowPos.x - ImGui::GetScrollX(), windowPos.y - ImGui::GetScrollY());
        textX = origin.x + gutterWidth + padLeft;
        textY = origin.y + padTop;

        ImDrawList* dl = ImGui::GetWindowDrawList();
        float fixedLeft = windowPos.x;
        float fixedRight = windowPos.x + windowSize.x;
        float contentTop = origin.y;
        float contentBottom = origin.y + totalHeight;

        // Gutter background.
        dl->AddRectFilled(ImVec2(fixedLeft, contentTop), ImVec2(fixedLeft + gutterWidth, contentBottom), U32(kColPane));

        int firstLine = std::max(0, static_cast<int>((ImGui::GetScrollY() - padTop) / lineHeight) - 1);
        int lastLine = std::min(LineCount() - 1,
                                static_cast<int>((ImGui::GetScrollY() + windowSize.y) / lineHeight) + 1);

        std::vector<MatchMark> matchMarks;
        CollectMatchMarks(matchMarks);
        int selStart = SelStart();
        int selEnd = SelEnd();
        int selStartLine = 0, selStartCol = 0, selEndLine = 0, selEndCol = 0;
        if (selStart != selEnd) {
            PosOf(selStart, selStartLine, selStartCol);
            PosOf(selEnd, selEndLine, selEndCol);
        }

        // Line backgrounds.
        for (int line = firstLine; line <= lastLine; ++line) {
            float lineY = textY + line * lineHeight;
            bool isCurrent = line == cursorLine_;
            bool isError = hasError_ && errorLine_ == line + 1;
            if (isCurrent) {
                dl->AddRectFilled(ImVec2(fixedLeft, lineY), ImVec2(fixedRight, lineY + lineHeight),
                                  U32(0xffffff, 0.038f));
            }
            if (isError) {
                dl->AddRectFilled(ImVec2(fixedLeft, lineY), ImVec2(fixedRight, lineY + lineHeight),
                                  U32(kColRed, 0.11f));
            }
        }

        // Gutter numbers and error marker.
        for (int line = firstLine; line <= lastLine; ++line) {
            float lineY = textY + line * lineHeight;
            bool isCurrent = line == cursorLine_;
            bool isError = hasError_ && errorLine_ == line + 1;
            char numBuf[16];
            std::snprintf(numBuf, sizeof(numBuf), "%d", line + 1);
            ImVec2 numSize = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, numBuf);
            ImU32 numColor = isError ? U32(kColRed) : (isCurrent ? U32(kColText) : U32(kColDim));
            dl->AddText(font, fs,
                        ImVec2(fixedLeft + gutterWidth - 10.0f - numSize.x, lineY),
                        numColor, numBuf);
            if (isError) {
                dl->AddCircleFilled(ImVec2(fixedLeft + 12.0f, lineY + lineHeight * 0.5f), 3.5f, U32(kColRed), 12);
            }
        }

        // Text area clipped to the right of the gutter.
        dl->PushClipRect(ImVec2(fixedLeft + gutterWidth + 1.0f, windowPos.y),
                         ImVec2(fixedRight, windowPos.y + windowSize.y), true);

        for (int line = firstLine; line <= lastLine; ++line) {
            const char* lineBegin = text_.data() + lineStarts_[line];
            const char* lineEnd = lineBegin + LineLength(line);
            float lineY = textY + line * lineHeight;
            const LineState& info = lines_[line];

            // Indent guides.
            int indentLevels = info.indentWidth / 4;
            for (int level = 1; level <= indentLevels; ++level) {
                float gx = textX + level * 4 * charWidth;
                if (gx < fixedLeft + gutterWidth) continue;
                dl->AddLine(ImVec2(gx, lineY), ImVec2(gx, lineY + lineHeight), U32(kColLine, 0.45f), 1.0f);
            }

            // Search matches.
            if (!searchQuery_.empty()) {
                for (int mi = 0; mi < static_cast<int>(searchMatches_.size()); ++mi) {
                    const auto& match = searchMatches_[static_cast<size_t>(mi)];
                    int ml = 0, mc = 0, ml2 = 0, mc2 = 0;
                    PosOf(match.first, ml, mc);
                    PosOf(match.first + match.second, ml2, mc2);
                    if (ml > line) break;
                    if (ml < line) continue;
                    if (ml == line) {
                        float x1 = textX + font->CalcTextSizeA(fs, FLT_MAX, 0.0f, lineBegin,
                                                               lineBegin + std::clamp(mc, 0, LineLength(line))).x;
                        int endCol = (ml2 == line) ? mc2 : LineLength(line);
                        float x2 = textX + font->CalcTextSizeA(fs, FLT_MAX, 0.0f, lineBegin,
                                                               lineBegin + std::clamp(endCol, 0, LineLength(line))).x;
                        float a = (searchIndex_ == mi) ? 0.32f : 0.16f;
                        dl->AddRectFilled(ImVec2(x1, lineY), ImVec2(x2, lineY + fs + 1.0f), U32(kColAmber, a), 2.0f);
                    }
                }
            }

            // Selection.
            if (selStart != selEnd && line >= selStartLine && line <= selEndLine) {
                int segStart = (line == selStartLine) ? selStartCol : 0;
                int segEnd = (line == selEndLine) ? selEndCol : LineLength(line);
                if (segEnd > segStart) {
                    int clampedStart = std::clamp(segStart, 0, LineLength(line));
                    int clampedEnd = std::clamp(segEnd, 0, LineLength(line));
                    float x1 = textX + font->CalcTextSizeA(fs, FLT_MAX, 0.0f, lineBegin,
                                                           lineBegin + clampedStart).x;
                    float x2 = textX + font->CalcTextSizeA(fs, FLT_MAX, 0.0f, lineBegin,
                                                           lineBegin + clampedEnd).x;
                    dl->AddRectFilled(ImVec2(x1, lineY), ImVec2(x2, lineY + fs + 1.0f), U32(kColBlue, 0.26f), 2.0f);
                }
            }

            // Matched brackets / block keywords.
            for (const auto& mark : matchMarks) {
                if (mark.line != line) continue;
                int c1 = std::clamp(mark.col, 0, LineLength(line));
                int c2 = std::clamp(mark.col + mark.length, 0, LineLength(line));
                float x1 = textX + font->CalcTextSizeA(fs, FLT_MAX, 0.0f, lineBegin, lineBegin + c1).x;
                float x2 = textX + font->CalcTextSizeA(fs, FLT_MAX, 0.0f, lineBegin, lineBegin + c2).x;
                dl->AddRectFilled(ImVec2(x1 - 1.0f, lineY - 0.5f), ImVec2(x2 + 1.0f, lineY + fs + 1.5f),
                                  U32(kColTeal, 0.22f), 3.0f);
            }

            // Tokens.
            float x = textX;
            int tokenCovered = 0;
            const auto& tokens = lineTokens_[line];
            for (const auto& token : tokens) {
                if (token.start > tokenCovered) {
                    const char* segBegin = lineBegin + tokenCovered;
                    const char* segEnd = lineBegin + token.start;
                    dl->AddText(font, fs, ImVec2(x, lineY), U32(TokenColor(TokenType::Plain)),
                                segBegin, segEnd);
                    x += font->CalcTextSizeA(fs, FLT_MAX, 0.0f, segBegin, segEnd).x;
                }
                const char* segBegin = lineBegin + token.start;
                const char* segEnd = segBegin + token.length;
                dl->AddText(font, fs, ImVec2(x, lineY), U32(TokenColor(token.type)), segBegin, segEnd);
                x += font->CalcTextSizeA(fs, FLT_MAX, 0.0f, segBegin, segEnd).x;
                tokenCovered = token.start + token.length;
            }
            if (tokenCovered < LineLength(line)) {
                const char* segBegin = lineBegin + tokenCovered;
                dl->AddText(font, fs, ImVec2(x, lineY), U32(TokenColor(TokenType::Plain)),
                            segBegin, lineEnd);
            }

            // Current line caret.
            if (line == cursorLine_ && focused_) {
                int clampedCursor = std::clamp(cursorCol_, 0, LineLength(line));
                float caretX = textX + font->CalcTextSizeA(fs, FLT_MAX, 0.0f, lineBegin,
                                                           lineBegin + clampedCursor).x;
                dl->AddLine(ImVec2(caretX, lineY + 0.5f), ImVec2(caretX, lineY + fs),
                            U32(kColPink), 2.0f);
            }
        }
        dl->PopClipRect();

        // Completion popup.
        if (completionActive_ && !completionCandidates_.empty()) {
            const float rowH = 21.0f;
            float boxW = 160.0f;
            for (const auto& candidate : completionCandidates_) {
                float w = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, candidate.c_str()).x + 26.0f;
                boxW = std::max(boxW, w);
            }
            float boxH = completionCandidates_.size() * rowH + 8.0f;
            const char* caretLineBegin = text_.data() + lineStarts_[std::clamp(cursorLine_, 0, LineCount() - 1)];
            int caretCol = std::clamp(cursorCol_, 0, LineLength(cursorLine_));
            float caretX = textX + font->CalcTextSizeA(fs, FLT_MAX, 0.0f, caretLineBegin,
                                                       caretLineBegin + caretCol).x;
            float caretY = textY + cursorLine_ * lineHeight + lineHeight + 2.0f;
            float boxX = std::clamp(caretX, windowPos.x + gutterWidth + 4.0f,
                                    std::max(windowPos.x + gutterWidth + 4.0f,
                                             windowPos.x + windowSize.x - boxW - 8.0f));
            float boxY = caretY;
            if (boxY + boxH > windowPos.y + windowSize.y - 8.0f)
                boxY = std::max(windowPos.y + 8.0f, caretY - lineHeight - boxH - 4.0f);
            dl->AddRectFilled(ImVec2(boxX, boxY), ImVec2(boxX + boxW, boxY + boxH),
                              U32(kColPane, 0.99f), 8.0f);
            dl->AddRect(ImVec2(boxX, boxY), ImVec2(boxX + boxW, boxY + boxH),
                        U32(kColLine), 8.0f, 0, 1.0f);
            for (int i = 0; i < static_cast<int>(completionCandidates_.size()); ++i) {
                float ry = boxY + 4.0f + i * rowH;
                if (i == completionIndex_) {
                    dl->AddRectFilled(ImVec2(boxX + 1.0f, ry), ImVec2(boxX + boxW - 1.0f, ry + rowH),
                                      U32(kColRaise));
                    dl->AddRectFilled(ImVec2(boxX + 1.0f, ry), ImVec2(boxX + 3.0f, ry + rowH), U32(kColPink));
                }
                dl->AddText(font, fs * 0.92f, ImVec2(boxX + 12.0f, ry + 2.0f),
                            U32(i == completionIndex_ ? kColText : kColBlue),
                            completionCandidates_[i].c_str());
            }
        }

        ImGui::PopFont();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(2);
}

void CodeEditor::Tick()
{
    if (validationDirty_ && GetTickCount64() >= validateAtTick_) {
        ValidateSyntax();
    }
}

bool CodeEditor::ValidateSyntax()
{
    hasError_ = false;
    errorLine_ = 0;
    errorMessage_.clear();
    lua_State* state = luaL_newstate();
    if (!state) return true;
    std::string chunk = "@" + (relativePath_.empty() ? FileName() : relativePath_);
    int status = luaL_loadbuffer(state, text_.data(), text_.size(), chunk.c_str());
    if (status != 0) {
        const char* msg = lua_tostring(state, -1);
        if (msg) {
            errorMessage_ = msg;
            size_t len = errorMessage_.size();
            for (size_t i = 0; i + 2 < len; ++i) {
                if (errorMessage_[i] == ':' && std::isdigit(static_cast<unsigned char>(errorMessage_[i + 1]))) {
                    size_t j = i + 1;
                    int line = 0;
                    while (j < len && std::isdigit(static_cast<unsigned char>(errorMessage_[j]))) {
                        line = line * 10 + (errorMessage_[j] - '0');
                        ++j;
                    }
                    if (j < len && errorMessage_[j] == ':') {
                        errorLine_ = line;
                        std::string cleaned = errorMessage_.substr(j + 1);
                        errorMessage_ = TrimLeft(cleaned);
                        break;
                    }
                }
            }
            if (errorLine_ == 0) errorLine_ = 1;
        } else {
            errorMessage_ = "syntax error";
            errorLine_ = 1;
        }
        hasError_ = true;
    }
    lua_close(state);
    validationDirty_ = false;
    return !hasError_;
}

void CodeEditor::SetExternalError(const std::string& message)
{
    hasError_ = true;
    errorLine_ = 0;
    errorMessage_ = message;
    validationDirty_ = false;
}

void CodeEditor::ClearError()
{
    hasError_ = false;
    errorLine_ = 0;
    errorMessage_.clear();
}

void CodeEditor::GoToLine(int line1Based)
{
    int line = std::clamp(line1Based - 1, 0, std::max(LineCount() - 1, 0));
    MoveCursor(line, 0, false);
    Focus();
}

void CodeEditor::ReloadFromDisk(const std::string& content, bool crlf)
{
    text_ = ExpandTabs(NormalizeNewlines(content));
    savedText_ = text_;
    crlf_ = crlf;
    cursorLine_ = cursorCol_ = anchorLine_ = anchorCol_ = 0;
    desiredCol_ = -1;
    undoStack_.clear();
    redoStack_.clear();
    RebuildLines();
    UpdateDirty();
    validationDirty_ = true;
    validateAtTick_ = 0;
    searchDirty_ = true;
    CloseCompletions();
    scrollToCursor_ = false;
    RemoveDraft();
}

void CodeEditor::DiscardChanges()
{
    text_ = savedText_;
    cursorLine_ = cursorCol_ = anchorLine_ = anchorCol_ = 0;
    desiredCol_ = -1;
    undoStack_.clear();
    redoStack_.clear();
    RebuildLines();
    UpdateDirty();
    validationDirty_ = true;
    validateAtTick_ = 0;
    searchDirty_ = true;
    CloseCompletions();
    RemoveDraft();
}

void CodeEditor::MarkRestoredFromDraft(const std::string& originalContent)
{
    savedText_ = ExpandTabs(NormalizeNewlines(originalContent));
    restoredDraft_ = true;
    UpdateDirty();
    validationDirty_ = true;
    validateAtTick_ = 0;
    ValidateSyntax();
}

bool CodeEditor::SaveFile(std::string& error)
{
    std::string content = text_;
    if (crlf_) {
        std::string converted;
        converted.reserve(content.size() + content.size() / 16);
        for (char c : content) {
            if (c == '\n') converted.push_back('\r');
            converted.push_back(c);
        }
        content.swap(converted);
    }
    if (!fs::WriteTextFile(fullPath_, content, error)) return false;
    savedText_ = text_;
    UpdateDirty();
    RemoveDraft();
    return true;
}

void CodeEditor::MarkSaved()
{
    savedText_ = text_;
    UpdateDirty();
    RemoveDraft();
}

bool CodeEditor::SaveDraft() const
{
    if (!dirty_ || draftPath_.empty()) return false;
    std::string error;
    return fs::WriteTextFile(draftPath_, text_, error);
}

void CodeEditor::RemoveDraft() const
{
    if (!draftPath_.empty()) DeleteFileA(draftPath_.c_str());
}

} // namespace moonloader
