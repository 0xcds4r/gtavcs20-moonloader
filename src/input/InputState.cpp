#include "InputState.hpp"

#include "core/WindowFocus.hpp"

#include <windows.h>

namespace moonloader {

InputState& InputState::Instance()
{
    static InputState instance;
    return instance;
}

void InputState::Reset()
{
    for (auto& key : keys_) key = Button{};
    focused_ = false;
}

void InputState::Update()
{
    const bool focused = IsOwnWindowFocused();
    if (!focused) {
        // Ignore all input while the game window is not in the foreground and
        // clear edges so a key held during focus loss does not get stuck.
        for (auto& key : keys_) key = Button{};
        focused_ = false;
        return;
    }
    focused_ = true;

    for (int vk = 0; vk < 256; ++vk) {
        Button& key = keys_[static_cast<size_t>(vk)];
        const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
        key.pressed = down && !key.down;
        key.released = !down && key.down;
        key.down = down;
    }
}

bool InputState::IsKeyDown(int vk) const
{
    if (!focused_ || !ValidKey(vk)) return false;
    return keys_[static_cast<size_t>(vk)].down;
}

bool InputState::IsKeyPressed(int vk) const
{
    if (!focused_ || !ValidKey(vk)) return false;
    return keys_[static_cast<size_t>(vk)].pressed;
}

bool InputState::IsKeyReleased(int vk) const
{
    if (!focused_ || !ValidKey(vk)) return false;
    return keys_[static_cast<size_t>(vk)].released;
}

bool InputState::IsAnyKeyDown() const
{
    if (!focused_) return false;
    for (const Button& key : keys_) if (key.down) return true;
    return false;
}

std::vector<int> InputState::GetDownKeys() const
{
    std::vector<int> result;
    if (!focused_) return result;
    for (int vk = 0; vk < 256; ++vk) {
        if (keys_[static_cast<size_t>(vk)].down) result.push_back(vk);
    }
    return result;
}

bool InputState::IsMouseDown(int vk) const { return IsKeyDown(vk); }
bool InputState::IsMousePressed(int vk) const { return IsKeyPressed(vk); }
bool InputState::IsMouseReleased(int vk) const { return IsKeyReleased(vk); }

} // namespace moonloader
