#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include <lua.h>
#include <lauxlib.h>

#ifdef _WIN32
#define PLUGIN_EXPORT __declspec(dllexport)
#else
#define PLUGIN_EXPORT
#endif

#define TFILESYSTEM_IMPLEMENTATION
#include "../../libs/TFilesystem.h"
#define TSTRING_IMPLEMENTATION
#include "../../libs/TString.h"

typedef struct Walk Walk;
typedef void (*file_fn)(lua_State *L, Walk *w, const char *path, const char *name);

struct Walk {
    int hidden;              /* include dot/hidden entries */
    int ignore_case;         /* case-insensitive matching */
    lua_Integer max_depth;   /* negative means unlimited */
    lua_Integer limit;       /* max results, 0 means unlimited */
    lua_Integer count;       /* results collected so far */
    int results;             /* stack index of the results table */
    const char *name_filter; /* basename substring filter, may be NULL */
    file_fn on_file;
    /* find_in_files state */
    const char *needle;
    size_t needle_len;
    int binary; /* also search files containing NUL bytes */
};

/* True when no filter is set or name contains it. */
static int name_matches(const Walk *w, const char *name) {
    return !w->name_filter || tstr_contains(name, w->name_filter, w->ignore_case);
}

/* ---- Filesystem helpers ---- */

/* Pushes dir joined with name. */
static const char *push_join(lua_State *L, const char *dir, const char *name) {
    size_t n = strlen(dir);
    if (n > 0 && is_path_sep(dir[n - 1])) return lua_pushfstring(L, "%s%s", dir, name);
    return lua_pushfstring(L, "%s/%s", dir, name);
}

typedef struct {
    lua_State *L;
    int names; /* stack index of the names array */
    int kinds; /* stack index of the name->kind table */
} ListCtx;

/* Adds name to the names array and records its kind. */
static bool add_entry(const char *name, tfs_kind kind, void *ud) {
    ListCtx *c = (ListCtx *) ud;

    lua_pushstring(c->L, name);
    lua_pushvalue(c->L, -1);
    lua_rawseti(c->L, c->names, (lua_Integer) lua_rawlen(c->L, c->names) + 1);
    lua_pushinteger(c->L, kind);
    lua_rawset(c->L, c->kinds);

    return true;
}

/*
 * Pushes an array of entry names and a name->kind table.
 * Returns 0 (pushing nothing) if the directory cannot be read.
 */
static int list_dir(lua_State *L, const char *dir, int hidden) {
    ListCtx c;
    lua_newtable(L);
    lua_newtable(L);

    c.L = L;
    c.names = lua_absindex(L, -2);
    c.kinds = lua_absindex(L, -1);

    if (!tfs_list_dir(dir, hidden, add_entry, &c)) {
        lua_pop(L, 2);
        return 0;
    }

    return 1;
}

/* what is this.... ffff.... skill issue */
static int cmp_names(const void *a, const void *b) {
    return strcmp(*(const char *const *) a, *(const char *const *) b);
}

static int walk_done(const Walk *w) { return w->limit > 0 && w->count >= w->limit; }

/* Visits files under dir in sorted order, recursing up to max_depth. */
static void walk(lua_State *L, Walk *w, const char *dir, lua_Integer depth) {
    int names, kinds;
    lua_Integer i, n;
    const char **sorted;

    luaL_checkstack(L, 8, "directory tree too deep");
    if (!list_dir(L, dir, w->hidden)) return;

    names = lua_absindex(L, -2);
    kinds = lua_absindex(L, -1);
    n = (lua_Integer) lua_rawlen(L, names);

    sorted = (const char **) lua_newuserdatauv(L, sizeof(char *) * (size_t) (n ? n : 1), 0);
    for (i = 0; i < n; i++) {
        lua_rawgeti(L, names, i + 1);
        sorted[i] = lua_tostring(L, -1); /* anchored by the names table */
        lua_pop(L, 1);
    }

    qsort(sorted, (size_t) n, sizeof(char *), cmp_names);

    for (i = 0; i < n && !walk_done(w); i++) {
        const char *name = sorted[i];
        const char *path;
        int kind;
        lua_getfield(L, kinds, name);
        kind = (int) lua_tointeger(L, -1);
        lua_pop(L, 1);
        path = push_join(L, dir, name);

        if (kind == TFS_KIND_FILE) {
            if (name_matches(w, name)) w->on_file(L, w, path, name);
        } else if (kind == TFS_KIND_DIR && (w->max_depth < 0 || depth < w->max_depth)) {
            walk(L, w, path, depth + 1);
        }

        lua_pop(L, 1);
    }

    lua_pop(L, 3);
}

/* Runs the walk from root. Returns 0 with an error message pushed on failure. */
static int walk_root(lua_State *L, Walk *w, const char *root, int allow_file) {
    tfs_kind kind = tfs_path_kind(root);

    if (kind == TFS_KIND_DIR) {
        walk(L, w, root, 0);
        return 1;
    }

    if (kind == TFS_KIND_FILE && allow_file) {
        if (name_matches(w, tfs_base_name(root))) w->on_file(L, w, root, tfs_base_name(root));
        return 1;
    }

    lua_pushfstring(L, "%s: not a %s", root, allow_file ? "file or directory" : "directory");
    return 0;
}

/* ---- Option parsing ---- */

static int opt_bool(lua_State *L, int idx, const char *key, int def) {
    int r = def;

    if (lua_isnoneornil(L, idx)) return def;

    if (lua_getfield(L, idx, key) != LUA_TNIL) r = lua_toboolean(L, -1);

    lua_pop(L, 1);
    return r;
}

static lua_Integer opt_int(lua_State *L, int idx, const char *key, lua_Integer def) {
    lua_Integer r = def;

    if (lua_isnoneornil(L, idx)) return def;

    if (lua_getfield(L, idx, key) != LUA_TNIL) {
        int ok;
        r = lua_tointegerx(L, -1, &ok);

        if (!ok) luaL_error(L, "option '%s' must be an integer", key);
    }

    lua_pop(L, 1);
    return r;
}

/* Returned string stays valid while the options table is unchanged. */
static const char *opt_str(lua_State *L, int idx, const char *key) {
    const char *r = NULL;
    if (lua_isnoneornil(L, idx)) return NULL;
    if (lua_getfield(L, idx, key) != LUA_TNIL) {
        r = lua_tostring(L, -1);
        if (!r) luaL_error(L, "option '%s' must be a string", key);
    }
    lua_pop(L, 1);
    return r;
}

static void init_walk(lua_State *L, Walk *w, int opts) {
    memset(w, 0, sizeof(*w));

    if (!lua_isnoneornil(L, opts)) luaL_checktype(L, opts, LUA_TTABLE);

    w->hidden = opt_bool(L, opts, "hidden", 0);
    w->ignore_case = opt_bool(L, opts, "ignore_case", 0);
    w->max_depth = opt_int(L, opts, "max_depth", -1);
    w->limit = opt_int(L, opts, "limit", 0);
}

static void append_result(lua_State *L, Walk *w) { lua_rawseti(L, w->results, ++w->count); }

/* ---- find_file(root, name [, opts]) ---- */

static void collect_path(lua_State *L, Walk *w, const char *path, const char *name) {
    (void) name;

    lua_pushstring(L, path);
    append_result(L, w);
}

static int find_file(lua_State *L) {
    Walk w;
    const char *root = luaL_checkstring(L, 1);
    const char *name = luaL_checkstring(L, 2);

    init_walk(L, &w, 3);

    w.name_filter = name;
    w.on_file = collect_path;

    lua_newtable(L);

    w.results = lua_gettop(L);
    if (!walk_root(L, &w, root, 0)) {
        luaL_pushfail(L);
        lua_insert(L, -2);
        return 2;
    }

    return 1;
}

/* ---- find_in_files(root, needle [, opts]) ---- */

/* 1-based column of the first match in line, or 0. */
static lua_Integer match_line(const Walk *w, const char *line, size_t len) {
    long off = tstr_find(line, len, w->needle, w->needle_len, w->ignore_case);

    return off < 0 ? 0 : (lua_Integer) off + 1;
}

static void push_match(
  lua_State *L, Walk *w, const char *path, lua_Integer lineno, lua_Integer col, const char *line, size_t len) {
    lua_createtable(L, 0, 4);
    lua_pushstring(L, path);
    lua_setfield(L, -2, "path");
    lua_pushinteger(L, lineno);
    lua_setfield(L, -2, "line");
    lua_pushinteger(L, col);
    lua_setfield(L, -2, "column");
    lua_pushlstring(L, line, len);
    lua_setfield(L, -2, "text");
    append_result(L, w);
}

/* Pushes the whole file content. Returns 0 (pushing nothing) if unreadable. */
static int read_file(lua_State *L, const char *path) {
    luaL_Buffer b;
    size_t n;

    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    luaL_buffinit(L, &b);

    do {
        char *p = luaL_prepbuffer(&b);
        n = fread(p, 1, LUAL_BUFFERSIZE, f);
        luaL_addsize(&b, n);
    } while (n == LUAL_BUFFERSIZE);

    fclose(f);
    luaL_pushresult(&b);

    return 1;
}

static void search_file(lua_State *L, Walk *w, const char *path, const char *name) {
    (void) name;

    const char *data;
    size_t size, start = 0;
    lua_Integer lineno = 0;

    if (!read_file(L, path)) return;

    data = lua_tolstring(L, -1, &size);

    if (!w->binary && memchr(data, '\0', size)) {
        lua_pop(L, 1);
        return;
    }

    while (start < size && !walk_done(w)) {
        const char *nl = memchr(data + start, '\n', size - start);
        size_t end = nl ? (size_t) (nl - data) : size;
        size_t len = end - start;
        lua_Integer col;
        lineno++;
        if (len > 0 && data[start + len - 1] == '\r') len--;
        col = match_line(w, data + start, len);
        if (col > 0) push_match(L, w, path, lineno, col, data + start, len);
        start = end + 1;
    }
    lua_pop(L, 1);
}

static int find_in_files(lua_State *L) {
    Walk w;
    const char *root = luaL_checkstring(L, 1);

    size_t nlen;
    const char *needle = luaL_checklstring(L, 2, &nlen);
    luaL_argcheck(L, nlen > 0, 2, "search text must not be empty");

    init_walk(L, &w, 3);

    w.name_filter = opt_str(L, 3, "include");
    w.binary = opt_bool(L, 3, "binary", 0);
    w.needle = needle;
    w.needle_len = nlen;
    w.on_file = search_file;

    lua_newtable(L);
    w.results = lua_gettop(L);
    if (!walk_root(L, &w, root, 1)) {
        luaL_pushfail(L);
        lua_insert(L, -2);

        return 2;
    }

    return 1;
}

PLUGIN_EXPORT int luaopen_find(lua_State *L) {
    const luaL_Reg functions[] = {
        { "find_file", find_file },
        { "find_in_files", find_in_files },
        { NULL, NULL },
    };

    luaL_newlib(L, functions);
    return 1;
}
