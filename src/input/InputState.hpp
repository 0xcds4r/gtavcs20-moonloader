#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace moonloader {

// Per-frame snapshot of keyboard/mouse state. Updated once per script tick so
// every script sees the same edges regardless of polling frequency.
class InputState {
public:
    static InputState& Instance();

    void Update();
    void Reset();

    bool IsFocused() const { return focused_; }
    bool IsKeyDown(int vk) const;
    bool IsKeyPressed(int vk) const;
    bool IsKeyReleased(int vk) const;
    bool IsMouseDown(int vk) const;
    bool IsMousePressed(int vk) const;
    bool IsMouseReleased(int vk) const;
    bool IsAnyKeyDown() const;
    std::vector<int> GetDownKeys() const;

private:
    struct Button {
        bool down = false;
        bool pressed = false;
        bool released = false;
    };

    static bool ValidKey(int vk) { return vk >= 0 && vk < 256; }

    std::array<Button, 256> keys_{};
    bool focused_ = false;
};

} // namespace moonloader
