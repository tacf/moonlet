#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef MOONLET_VERSION
#define MOONLET_VERSION "dev"
#endif

#ifdef _WIN32
#include <io.h>
#define isatty _isatty
#else
#include <unistd.h>
#endif

#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>

/* Lua uses .so on Linux/macOS and .dll on Windows. */
#ifdef _WIN32
#define MODULE_SUFFIX ".dll"
#else
#define MODULE_SUFFIX ".so"
#endif

/* host.load(name, path): load a compiled C module by its exact filename.
 * package.loadlib retains the OS library handle for the Lua state's lifetime.
 */
static int host_load(lua_State *L) {
    const char *name = luaL_checkstring(L, 1);
    const char *path = luaL_checkstring(L, 2);
    size_t len = strlen(name);
    if (len == 0 || !(isalpha((unsigned char) name[0]) || name[0] == '_'))
        return luaL_error(L, "invalid module name: %s", name);
    for (size_t i = 1; i < len; ++i) {
        unsigned char c = (unsigned char) name[i];
        if (!(isalnum(c) || c == '_' || c == '.')) return luaL_error(L, "invalid module name: %s", name);
    }

    lua_getglobal(L, "package");
    int pkg = lua_gettop(L);
    lua_getfield(L, pkg, "loaded");
    int loaded = lua_gettop(L);

    lua_getfield(L, loaded, name);
    if (lua_toboolean(L, -1)) return 1; /* Same cached module as require(). */
    lua_pop(L, 1);

    luaL_gsub(L, name, ".", "_");
    lua_pushfstring(L, "luaopen_%s", lua_tostring(L, -1));

    lua_getfield(L, pkg, "loadlib");
    lua_pushstring(L, path);
    lua_pushvalue(L, -3); /* Generated luaopen_* symbol. */
    if (lua_pcall(L, 2, 2, 0) != LUA_OK) return lua_error(L);
    if (!lua_isfunction(L, -2))
        return luaL_error(L, "cannot load %s: %s", name, lua_tostring(L, -1) ? lua_tostring(L, -1) : "unknown error");

    lua_pop(L, 1); /* Discard loadlib's second result (nil on success). */
    lua_pushstring(L, name);
    lua_pushstring(L, path);
    if (lua_pcall(L, 2, 1, 0) != LUA_OK) return lua_error(L);

    /* A C loader normally returns a module table; nil means 'loaded'. */
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_getfield(L, loaded, name);
        if (!lua_toboolean(L, -1)) {
            lua_pop(L, 1);
            lua_pushboolean(L, 1);
        }
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, loaded, name);

    /* Keep the exact path for modules loaded through host.load(). */
    lua_getglobal(L, "host");
    lua_getfield(L, -1, "native_paths");
    lua_pushstring(L, path);
    lua_setfield(L, -2, name);
    lua_pop(L, 2);
    return 1;
}

/* host.add_module_dir(dir): add a directory to Lua's native module search path. */
static int host_add_module_dir(lua_State *L) {
    const char *dir = luaL_checkstring(L, 1);
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "cpath");
    const char *old_path = luaL_checkstring(L, -1);
    lua_pushfstring(L, "%s/?" MODULE_SUFFIX ";%s/?/init" MODULE_SUFFIX ";%s", dir, dir, old_path);
    lua_setfield(L, -3, "cpath");
    lua_pop(L, 2);
    return 0;
}

/* Project-relative Lua source modules can also be imported with require(). */
static int host_add_lua_dir(lua_State *L) {
    const char *dir = luaL_checkstring(L, 1);
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "path");
    const char *old_path = luaL_checkstring(L, -1);
    lua_pushfstring(L, "%s/?.lua;%s/?/init.lua;%s", dir, dir, old_path);
    lua_setfield(L, -3, "path");
    lua_pop(L, 2);
    return 0;
}

static void register_host(lua_State *L) {
    lua_newtable(L);
    lua_pushcfunction(L, host_load);
    lua_setfield(L, -2, "load");
    lua_pushcfunction(L, host_add_module_dir);
    lua_setfield(L, -2, "add_module_dir");
    lua_pushcfunction(L, host_add_lua_dir);
    lua_setfield(L, -2, "add_lua_dir");
    lua_newtable(L);
    lua_setfield(L, -2, "native_paths");
    lua_pushliteral(L, MOONLET_VERSION);
    lua_setfield(L, -2, "version");
    lua_pushliteral(L, LUA_RELEASE);
    lua_setfield(L, -2, "lua_release");
    lua_setglobal(L, "host");
}

/* Introspection is written in Lua so scripts can easily adapt the output. */
static int register_helpers(lua_State *L) {
    static const char helpers[] = "function host.modules()\n"
                                  "  local result = {}\n"
                                  "  for name, value in pairs(package.loaded) do\n"
                                  "    if value then result[#result + 1] = name end\n"
                                  "  end\n"
                                  "  table.sort(result)\n"
                                  "  return result\n"
                                  "end\n"
                                  "function host.module_info(name)\n"
                                  "  assert(type(name) == 'string', 'module name must be a string')\n"
                                  "  local value = package.loaded[name]\n"
                                  "  local lua_candidate = package.searchpath(name, package.path)\n"
                                  "  local native_candidate = package.searchpath(name, package.cpath)\n"
                                  "  return {name=name, loaded=not not value, value_type=type(value),\n"
                                  "          native_path=host.native_paths[name],\n"
                                  "          lua_candidate=lua_candidate, native_candidate=native_candidate}\n"
                                  "end\n"
                                  "function host.show_modules()\n"
                                  "  local names = host.modules()\n"
                                  "  print(('Loaded modules (%d):'):format(#names))\n"
                                  "  for _, name in ipairs(names) do\n"
                                  "    local exact = host.native_paths[name]\n"
                                  "    print('  '..name..(exact and ('  ['..exact..']') or ''))\n"
                                  "  end\n"
                                  "end\n"
                                  "function host.show_paths()\n"
                                  "  print('Lua modules (package.path):\\n'..package.path)\n"
                                  "  print('Native modules (package.cpath):\\n'..package.cpath)\n"
                                  "end\n";
    if (luaL_loadstring(L, helpers) != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) {
        fprintf(stderr, "failed to initialize host helpers: %s\n", lua_tostring(L, -1));
        lua_pop(L, 1);
        return 0;
    }
    return 1;
}

static int traceback(lua_State *L) {
    const char *message = lua_tostring(L, 1);
    if (!message) message = "(non-string Lua error)";
    luaL_traceback(L, L, message, 1);
    return 1;
}

static int protected_call(lua_State *L, int nargs, int nresults) {
    int function_index = lua_gettop(L) - nargs;
    lua_pushcfunction(L, traceback);
    lua_insert(L, function_index);
    int result = lua_pcall(L, nargs, nresults, function_index);
    lua_remove(L, function_index);
    if (result != LUA_OK) {
        fprintf(stderr, "%s\n", lua_tostring(L, -1));
        lua_pop(L, 1);
    }
    return result == LUA_OK;
}

static int run_string(lua_State *L, const char *source) {
    if (luaL_loadstring(L, source) != LUA_OK) {
        fprintf(stderr, "%s\n", lua_tostring(L, -1));
        lua_pop(L, 1);
        return 0;
    }
    return protected_call(L, 0, 0);
}

static int run_file(lua_State *L, const char *filename, int argc, char **argv) {
    lua_createtable(L, argc, 1);
    lua_pushstring(L, filename);
    lua_rawseti(L, -2, 0);
    for (int i = 0; i < argc; ++i) {
        lua_pushstring(L, argv[i]);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setglobal(L, "arg");

    if (luaL_loadfile(L, filename) != LUA_OK) {
        fprintf(stderr, "%s\n", lua_tostring(L, -1));
        lua_pop(L, 1);
        return 0;
    }
    for (int i = 0; i < argc; ++i) lua_pushstring(L, argv[i]);
    return protected_call(L, argc, 0);
}

/* Portable dynamic line reader: unlike POSIX getline, also works with MSVC. */
static char *read_line(void) {
    size_t capacity = 128;
    size_t length = 0;
    char *buffer = malloc(capacity);
    if (!buffer) return NULL;
    int ch;
    while ((ch = fgetc(stdin)) != EOF) {
        if (length + 1 == capacity) {
            if (capacity > ((size_t) -1) / 2) {
                free(buffer);
                return NULL;
            }
            size_t larger = capacity * 2;
            char *new_buffer = realloc(buffer, larger);
            if (!new_buffer) {
                free(buffer);
                return NULL;
            }
            capacity = larger;
            buffer = new_buffer;
        }
        buffer[length++] = (char) ch;
        if (ch == '\n') break;
    }
    if (length == 0 && ch == EOF) {
        free(buffer);
        return NULL;
    }
    buffer[length] = '\0';
    return buffer;
}

static void repl(lua_State *L) {
    int interactive = isatty(0);
    if (interactive) puts("moonlet v" MOONLET_VERSION " (" LUA_RELEASE ") - .quit to exit");

    while (1) {
        if (interactive) {
            fputs("> ", stdout);
            fflush(stdout);
        }
        char *line = read_line();
        if (!line) break;
        if (strcmp(line, ".quit\n") == 0 || strcmp(line, ".quit") == 0 || strcmp(line, ".quit\r\n") == 0) {
            free(line);
            break;
        }
        if (line[0] == '\0' || line[0] == '\n') {
            free(line);
            continue;
        }

        /* = expression is handy for inspecting values in the REPL. */
        const char *source = line;
        char *expression = NULL;
        if (line[0] == '=') {
            size_t needed = strlen(line) + sizeof("return ");
            expression = malloc(needed);
            if (!expression) {
                fputs("out of memory\n", stderr);
                free(line);
                break;
            }
            snprintf(expression, needed, "return %s", line + 1);
            source = expression;
        }
        int status = luaL_loadstring(L, source);
        free(expression);
        free(line);
        if (status != LUA_OK) {
            fprintf(stderr, "%s\n", lua_tostring(L, -1));
            lua_pop(L, 1);
            continue;
        }
        if (!protected_call(L, 0, LUA_MULTRET)) continue;
        int nresults = lua_gettop(L);
        if (nresults > 0) {
            lua_getglobal(L, "print");
            lua_insert(L, 1);
            (void) protected_call(L, nresults, 0);
        }
        lua_settop(L, 0);
    }
}

static void usage(const char *exe) {
    printf("Usage: %s [--module-dir DIR ...] [-e LUA_CODE] [file.lua | folder] [args...]\n", exe);
    puts("Targeting a folder runs <folder>/main.lua.");
    puts("No Target starts the runtime in REPL mode.");
    puts("In Lua: require('greeter') or host.load('greeter', './greeter.so').");
}

static void prepend(lua_State *L, lua_CFunction function, const char *dir) {
    lua_pushstring(L, dir);
    function(L);
    lua_settop(L, 0);
}

static char *join_path(const char *dir, const char *name) {
    size_t len = strlen(dir) + strlen(name) + 2;
    char *result = malloc(len);
    if (!result) return NULL;
    snprintf(result, len, "%s%s%s", dir,
      (dir[0] && dir[strlen(dir) - 1] != '/' && dir[strlen(dir) - 1] != '\\') ? "/" : "", name);
    return result;
}

static char *script_directory(const char *filename) {
    const char *end = strrchr(filename, '/');
    const char *windows_separator = strrchr(filename, '\\');
    if (!end || (windows_separator && windows_separator > end)) end = windows_separator;
    if (!end) return join_path(".", "");
    size_t count = (size_t) (end - filename);
    if (count == 0) count = 1; /* /script.lua -> / */
    char *dir = malloc(count + 1);
    if (dir) {
        memcpy(dir, filename, count);
        dir[count] = '\0';
    }
    return dir;
}

static int is_directory(const char *path) {
#ifdef _WIN32
    struct _stat info;
    return _stat(path, &info) == 0 && (info.st_mode & _S_IFDIR) != 0;
#else
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
#endif
}

static int add_project_paths(lua_State *L, const char *dir) {
    static const char *const children[] = { "modules", "plugins", "build/modules", "build/plugins" };
    prepend(L, host_add_lua_dir, dir);
    prepend(L, host_add_module_dir, dir);
    for (size_t i = 0; i < sizeof(children) / sizeof(children[0]); ++i) {
        char *path = join_path(dir, children[i]);
        if (!path) return 0;
        prepend(L, host_add_module_dir, path);
        free(path);
    }
    return 1;
}

int main(int argc, char **argv) {
    lua_State *L = luaL_newstate();
    if (!L) {
        fputs("could not create Lua state\n", stderr);
        return EXIT_FAILURE;
    }
    luaL_checkversion(L); /* Detect header/library ABI mismatches at startup. */
    luaL_openlibs(L);
    register_host(L);
    if (!register_helpers(L)) {
        lua_close(L);
        return EXIT_FAILURE;
    }

    /* Collect options before launching any Lua so explicit paths win. */
    const char **module_dirs = calloc((size_t) argc, sizeof(*module_dirs));
    const char **evals = calloc((size_t) argc, sizeof(*evals));
    if (!module_dirs || !evals) {
        fputs("out of memory\n", stderr);
        free(module_dirs);
        free(evals);
        lua_close(L);
        return EXIT_FAILURE;
    }
    int ndirs = 0;
    int nevals = 0;
    int i = 1;
    int success = 1; /* TODO: can we use getopts? Function Wrapper? */
    while (i < argc) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            free(module_dirs);
            free(evals);
            lua_close(L);
            return EXIT_SUCCESS;
        }
        if (strcmp(argv[i], "--module-dir") == 0) {
            if (++i == argc) {
                usage(argv[0]);
                success = 0;
                break;
            }
            module_dirs[ndirs++] = argv[i++];
        } else if (strcmp(argv[i], "-e") == 0) {
            if (++i == argc) {
                usage(argv[0]);
                success = 0;
                break;
            }
            evals[nevals++] = argv[i++];
        } else if (strcmp(argv[i], "--") == 0) {
            ++i;
            break;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            usage(argv[0]);
            success = 0;
            break;
        } else {
            break;
        }
    }

    char *script = NULL;
    char *project_dir = NULL;
    if (success && i < argc) {
        if (is_directory(argv[i])) {
            script = join_path(argv[i], "main.lua");
            project_dir = join_path(argv[i], "");
        } else {
            script = join_path("", argv[i]);
            project_dir = script_directory(argv[i]);
        }
        if (!script || !project_dir) success = 0;
    }

    if (success) {
        /* These are searched after project-local and explicit directories. 
         * TODO: make this more robust   
        */
        static const char *const defaults[] = { "./modules", "./build/modules" };
        for (size_t j = 0; j < sizeof(defaults) / sizeof(defaults[0]); ++j)
            prepend(L, host_add_module_dir, defaults[j]);
        if (project_dir && !add_project_paths(L, project_dir)) success = 0;
        for (int j = 0; j < ndirs && success; ++j) prepend(L, host_add_module_dir, module_dirs[j]);
        for (int j = 0; j < nevals && success; ++j) success = run_string(L, evals[j]);
    }

    if (success && script) success = run_file(L, script, argc - i - 1, argv + i + 1);
    else if (success && nevals == 0) repl(L);

    free(script);
    free(project_dir);
    free(module_dirs);
    free(evals);
    lua_close(L);
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
