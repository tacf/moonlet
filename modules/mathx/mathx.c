#include <lua.h>
#include <lauxlib.h>

#ifdef _WIN32
#define PLUGIN_EXPORT __declspec(dllexport)
#else
#define PLUGIN_EXPORT
#endif

static int square(lua_State *L) {
    lua_Number x = luaL_checknumber(L, 1);
    lua_pushnumber(L, x * x);
    return 1;
}

static int clamp(lua_State *L) {
    lua_Number x = luaL_checknumber(L, 1);
    lua_Number lo = luaL_checknumber(L, 2);
    lua_Number hi = luaL_checknumber(L, 3);
    luaL_argcheck(L, lo <= hi, 2, "minimum exceeds maximum");
    lua_pushnumber(L, x < lo ? lo : (x > hi ? hi : x));
    return 1;
}

PLUGIN_EXPORT int luaopen_mathx(lua_State *L) {
    const luaL_Reg functions[] = { { "square", square }, { "clamp", clamp }, { NULL, NULL } };
    luaL_newlib(L, functions);
    return 1;
}
