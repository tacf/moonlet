#include <lua.h>
#include <lauxlib.h>

#ifdef _WIN32
#define PLUGIN_EXPORT __declspec(dllexport)
#else
#define PLUGIN_EXPORT
#endif

static int hello(lua_State *L) {
    const char *name = luaL_optstring(L, 1, "world");
    lua_pushfstring(L, "Hello, %s!", name);
    return 1;
}

static int add(lua_State *L) {
    lua_Number a = luaL_checknumber(L, 1);
    lua_Number b = luaL_checknumber(L, 2);
    lua_pushnumber(L, a + b);
    return 1;
}

/* This export name is the Lua module ABI convention. */
PLUGIN_EXPORT int luaopen_greeter(lua_State *L) {
    const luaL_Reg functions[] = { { "hello", hello }, { "add", add }, { NULL, NULL } };
    luaL_newlib(L, functions);
    return 1;
}
