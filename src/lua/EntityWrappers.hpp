#pragma once

struct lua_State;

namespace moonloader {

// Registers Lua-side OOP wrappers (Ped/Vehicle/Object) around the handle-based APIs.
void RegisterEntityWrappers(lua_State* state);

}
