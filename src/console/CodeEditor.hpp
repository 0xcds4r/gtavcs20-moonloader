#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "imgui.h"

namespace moonloader {

class CodeEditor {
public:
    enum class TokenType : uint8_t {
        Plain,
        Keyword,
        String,
        Number,
        Comment,
        Builtin,
        Operator
    };

    struct Token {
        int start = 0;
        int length = 0;
        TokenType type = TokenType::Plain;
    };

    struct Snapshot {
        std::string text;
        int cursorLine = 0;
        int cursorCol = 0;
        int anchorLine = 0;
        int anchorCol = 0;
    };

    struct MatchMark {
        int line = 0;
        int col = 0;
        int length = 1;
    };

    CodeEditor(std::string fullPath, std::string relativePath, std::string content,
               bool crlf, std::string draftPath);

    const std::string& Path() const { return fullPath_; }
    const std::string& RelativePath() const { return relativePath_; }
    std::string FileName() const;
    const std::string& Text() const { return text_; }
    bool IsCrlf() const { return crlf_; }
    bool IsDirty() const { return dirty_; }
    bool IsRestoredDraft() const { return restoredDraft_; }
    bool HasError() const { return hasError_; }
    int ErrorLine() const { return errorLine_; } // 1-based, 0 when no line (load error)
    const std::string& ErrorMessage() const { return errorMessage_; }
    int CursorLine() const { return cursorLine_; } // 0-based
    int CursorCol() const { return cursorCol_; } // 0-based byte column
    int SelectionLength() const;
    int LineCount() const { return static_cast<int>(lineStarts_.size()); }
    int LineLength(int line) const;
    int SearchMatchCount() const;
    int SearchIndex() const { return searchIndex_; }
    bool HasFocus() const { return focused_; }
    bool RequestFind() { bool value = requestFind_; requestFind_ = false; return value; }
    bool RequestReplace() { bool value = requestReplace_; requestReplace_ = false; return value; }
    bool RequestGoto() { bool value = requestGoto_; requestGoto_ = false; return value; }

    void Focus() { focusRequested_ = true; }
    void SetExternalError(const std::string& message);
    void ClearError();

    bool SaveFile(std::string& error);
    void MarkSaved();
    void ReloadFromDisk(const std::string& content, bool crlf);
    void DiscardChanges();
    void RemoveDraft() const;
    bool SaveDraft() const;
    void MarkRestoredFromDraft(const std::string& originalContent);

    bool ValidateSyntax();
    void Tick();
    void GoToLine(int line1Based);
    void SelectRange(int startOffset, int endOffset);

    void SetSearch(const std::string& query, bool caseSensitive);
    const std::string& SearchQuery() const { return searchQuery_; }
    bool FindNext();
    bool FindPrev();
    bool ReplaceCurrent(const std::string& replacement);
    int ReplaceAll(const std::string& replacement);

    void Render(ImVec2 size);

private:
    struct LineState {
        int startOffset = 0;
        int length = 0;
        int indentWidth = 0;
    };

    struct TokenRef {
        int line = 0;
        int col = 0;
        int length = 0;
        std::string text;
    };

    void RebuildLines();
    void RebuildTokens();
    void UpdateDirty();
    void PushUndo(bool coalesce = false);
    void RestoreSnapshot(const Snapshot& snapshot);
    void EditText(int start, int end, const std::string& replacement, bool coalesce = false);
    void MoveCursor(int line, int col, bool extend);
    void MoveCursorOffset(int offset, bool extend);
    void ClampCursor();
    void InsertText(const std::string& text);
    void InsertTypedChar(const std::string& utf8);
    void InsertNewline();
    void Backspace();
    void DeleteForward();
    void CopySelection(bool cut);
    void PasteClipboard();
    void Undo();
    void Redo();
    void IndentSelection(bool dedent);
    void ToggleComment();
    int OffsetOf(int line, int col) const;
    void PosOf(int offset, int& line, int& col) const;
    int SelStart() const;
    int SelEnd() const;
    bool HasSelection() const { return SelStart() != SelEnd(); }
    std::string SelectedText() const;
    void DeleteSelection();
    void UpdateSearch();
    void UpdateCompletions(bool manual);
    void CloseCompletions() { completionActive_ = false; completionCandidates_.clear(); completionIndex_ = 0; }
    void AcceptCompletion();
    void HandleKeyboard();
    void HandleMouse(bool hovered, const ImVec2& textOrigin, float textX, float textY,
                     float lineHeight, float charWidth, float gutterWidth);
    void EnsureCursorVisible(const ImVec2& windowPos, const ImVec2& windowSize,
                             float textX, float textY, float lineHeight, float charWidth,
                             float gutterWidth);
    float PrefixWidth(const char* begin, const char* end, float fontSize) const;
    void CollectMatchMarks(std::vector<MatchMark>& marks) const;

    std::string fullPath_;
    std::string relativePath_;
    std::string draftPath_;
    std::string text_;
    std::string savedText_;
    bool crlf_ = false;
    bool dirty_ = false;
    bool restoredDraft_ = false;

    std::vector<int> lineStarts_;
    std::vector<LineState> lines_;
    std::vector<std::vector<Token>> lineTokens_;

    int cursorLine_ = 0;
    int cursorCol_ = 0;
    int anchorLine_ = 0;
    int anchorCol_ = 0;
    int desiredCol_ = -1;
    bool focused_ = false;
    bool focusRequested_ = false;

    std::vector<Snapshot> undoStack_;
    std::vector<Snapshot> redoStack_;
    uint64_t lastEditTick_ = 0;
    static constexpr size_t kMaxUndo = 400;

    bool tokensDirty_ = true;
    bool validationDirty_ = true;
    uint64_t validateAtTick_ = 0;
    bool hasError_ = false;
    int errorLine_ = 0;
    std::string errorMessage_;

    std::string searchQuery_;
    bool searchCaseSensitive_ = false;
    std::vector<std::pair<int, int>> searchMatches_;
    int searchIndex_ = -1;
    bool searchDirty_ = false;

    bool completionActive_ = false;
    std::vector<std::string> completionCandidates_;
    int completionIndex_ = 0;
    int completionPrefixLength_ = 0;

    bool requestFind_ = false;
    bool requestReplace_ = false;
    bool requestGoto_ = false;
    bool scrollToCursor_ = false;

    float fontSize_ = 15.0f;
    float scrollX_ = 0.0f;
    bool dragging_ = false;
    bool lastTypedWasIdent_ = false;
};

} // namespace moonloader
