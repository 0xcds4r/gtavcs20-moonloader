#pragma once

struct lua_State;

namespace moonloader {

// Scalar key/value store shared between all Lua script states.
class SharedState {
public:
    static int Open(lua_State* state);
};

} // namespace moonloader
