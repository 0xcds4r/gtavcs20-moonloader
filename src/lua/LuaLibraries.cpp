#include "LuaLibraries.hpp"
#include "SharedState.hpp"

#include <cstring>

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

extern "C" {
int luaopen_lfs(lua_State* state);
int luaopen_lpeg(lua_State* state);
int luaopen_cjson(lua_State* state);
int luaopen_cjson_safe(lua_State* state);
int luaopen_socket_core(lua_State* state);
int luaopen_mime_core(lua_State* state);
int luaopen_ssl_core(lua_State* state);
int luaopen_ssl_context(lua_State* state);
int luaopen_ssl_x509(lua_State* state);
int luaopen_ssl_config(lua_State* state);
}

namespace moonloader {

namespace {

#include "EmbeddedLua.inc"

void SetPreloadCFunction(lua_State* state, const char* name, lua_CFunction fn)
{
    lua_pushcfunction(state, fn);
    lua_setfield(state, -2, name);
}

void SetPreloadLuaModule(lua_State* state, const char* name, const char* code)
{
    if (luaL_loadbuffer(state, code, std::strlen(code), name) != 0) {
        lua_pop(state, 1);
        return;
    }
    lua_setfield(state, -2, name);
}

}

void RegisterLuaLibraries(lua_State* state)
{
    lua_getglobal(state, "package");
    if (!lua_istable(state, -1)) {
        lua_pop(state, 1);
        return;
    }
    lua_getfield(state, -1, "preload");
    if (!lua_istable(state, -1)) {
        lua_pop(state, 2);
        return;
    }

    SetPreloadCFunction(state, "lfs", &luaopen_lfs);
    SetPreloadCFunction(state, "lpeg", &luaopen_lpeg);
    SetPreloadCFunction(state, "cjson", &luaopen_cjson);
    SetPreloadCFunction(state, "cjson.safe", &luaopen_cjson_safe);
    SetPreloadCFunction(state, "socket.core", &luaopen_socket_core);
    SetPreloadCFunction(state, "mime.core", &luaopen_mime_core);
    SetPreloadCFunction(state, "ssl.core", &luaopen_ssl_core);
    SetPreloadCFunction(state, "ssl.context", &luaopen_ssl_context);
    SetPreloadCFunction(state, "ssl.x509", &luaopen_ssl_x509);
    SetPreloadCFunction(state, "ssl.config", &luaopen_ssl_config);
    SetPreloadCFunction(state, "shared", &SharedState::Open);

    SetPreloadLuaModule(state, "socket", kLuaSocket);
    SetPreloadLuaModule(state, "mime", kLuaMime);
    SetPreloadLuaModule(state, "ltn12", kLuaLtn12);
    SetPreloadLuaModule(state, "socket.url", kLuaUrl);
    SetPreloadLuaModule(state, "socket.headers", kLuaHeaders);
    SetPreloadLuaModule(state, "socket.http", kLuaHttp);
    SetPreloadLuaModule(state, "socket.tp", kLuaTp);
    SetPreloadLuaModule(state, "socket.ftp", kLuaFtp);
    SetPreloadLuaModule(state, "socket.smtp", kLuaSmtp);
    SetPreloadLuaModule(state, "mbox", kLuaMbox);
    SetPreloadLuaModule(state, "ssl", kLuaSsl);
    SetPreloadLuaModule(state, "ssl.https", kLuaHttps);

    lua_pop(state, 2);
    SharedState::Open(state);
    lua_pushvalue(state, -1);
    lua_setglobal(state, "shared");
    lua_getglobal(state, "package");
    if (lua_istable(state, -1)) {
        lua_getfield(state, -1, "loaded");
        if (lua_istable(state, -1)) {
            lua_pushvalue(state, 1);
            lua_setfield(state, -2, "shared");
        }
        lua_pop(state, 1);
    }
    lua_pop(state, 2);
}

}
