/*
 * Moonlet native module template.
 *
 * 1. Copy to modules/<name>/<name>.c
 * 2. Replace every "mymod" with <name>
 * 3. Add <name> to MODULES in the Makefile (and CMakeLists.txt)
 *
 * Lua usage:
 *   local mymod = require("mymod")
 *   print(mymod.greet("moon"))
 */

#include <lua.h>
#include <lauxlib.h>

#ifdef _WIN32
#define PLUGIN_EXPORT __declspec(dllexport)
#else
#define PLUGIN_EXPORT
#endif

#define MYMOD_VERSION "0.1.0"

/* ==================== PRIVATE HELPERS ================== */

static lua_Integer clamp_int(lua_Integer v, lua_Integer lo, lua_Integer hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* ==================== LUA FUNCTIONS ==================== */

/* greet([name]) -> string */
static int mymod_greet(lua_State *L) {
    const char *name = luaL_optstring(L, 1, "world");
    lua_pushfstring(L, "Hello, %s!", name);
    return 1;
}

/* clamp(value, lo, hi) -> integer, raises on invalid range */
static int mymod_clamp(lua_State *L) {
    lua_Integer v = luaL_checkinteger(L, 1);
    lua_Integer lo = luaL_checkinteger(L, 2);
    lua_Integer hi = luaL_checkinteger(L, 3);
    luaL_argcheck(L, lo <= hi, 3, "hi must be >= lo");
    lua_pushinteger(L, clamp_int(v, lo, hi));
    return 1;
}

/* sum(list) -> number, count */
static int mymod_sum(lua_State *L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_Integer n = luaL_len(L, 1);
    lua_Number total = 0;
    for (lua_Integer i = 1; i <= n; i++) {
        lua_geti(L, 1, i);
        total += luaL_checknumber(L, -1);
        lua_pop(L, 1);
    }
    lua_pushnumber(L, total);
    lua_pushinteger(L, n);
    return 2;
}

/* stats(list) -> { min = number, max = number } or nil, err */
static int mymod_stats(lua_State *L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    lua_Integer n = luaL_len(L, 1);
    if (n == 0) {
        lua_pushnil(L);
        lua_pushliteral(L, "empty list");
        return 2;
    }

    lua_Number min = 0, max = 0;
    for (lua_Integer i = 1; i <= n; i++) {
        lua_geti(L, 1, i);
        lua_Number v = luaL_checknumber(L, -1);
        lua_pop(L, 1);
        if (i == 1 || v < min) min = v;
        if (i == 1 || v > max) max = v;
    }

    lua_createtable(L, 0, 2);
    lua_pushnumber(L, min);
    lua_setfield(L, -2, "min");
    lua_pushnumber(L, max);
    lua_setfield(L, -2, "max");
    return 1;
}

/* ==================== ENTRY POINT ====================== */

/* Name must be luaopen_<module name> */
PLUGIN_EXPORT int luaopen_mymod(lua_State *L) {
    const luaL_Reg functions[] = {
        { "greet", mymod_greet },
        { "clamp", mymod_clamp },
        { "sum", mymod_sum },
        { "stats", mymod_stats },
        { NULL, NULL },
    };
    luaL_newlib(L, functions);

    lua_pushliteral(L, MYMOD_VERSION);
    lua_setfield(L, -2, "version");
    return 1;
}
