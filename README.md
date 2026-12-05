# moonlet: a cross-platform extensible Lua runtime in C

Moonlet is an attempt at an ideia i've had a while back of replacing `sh` 
scripting with something for digestable. Obviously noone is gonna drop bash
scripting anytime soon but i wanted to se if we could make a small runtime,
extensible and with a somewhat acceptable language. I would preferably write
my own but given the ecosystem and simplicity Lua feels right for now.

`moonlet` is for now just a simple wrapper on top of Lua `5.5` that allows you
to extend it either with extra lua code or through compiled C modules. The point
is to keep the core as small as possible and you are responsible for extending it
as much as you like (obviously the ideia was that you could reuse other peoples
modules and extensions).

## Modules

Modules are simply Lua C modules exposing `luaopen_<name>(lua_State *)` and
returning a module table.

Read about current implemented modules in [docs/modules.md](./docs/modules.md).

## Requirements

- Windows, macOS, or Linux.
- A C11 compiler and CMake 3.18+

## Templates

Some basic templates (because i snippets are cool but depend on your editor)
showcasing how to setup basic module stuff is available in `helper_templates/`

## Build and test

Cross-platform CMake (recommended):

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
./build/moonlet -e 'print(host.lua_release)'   # Lua 5.5.1 (Linux/macOS)
```

This will pull Lua code and build from it.

To build completely offline with an already unpacked official Lua archive:

```sh
cmake -S . -B build -DMOONLET_LUA_SOURCE_DIR=/path/to/lua-5.5.1
cmake --build build --config Release
```

If you *prefer* to use a system-installed Lua 5.5.1 SDK instead of fetching
it, set `-DMOONLET_USE_SYSTEM_LUA=ON`. For nonstandard installation locations,
also specify `-DLUA_INCLUDE_DIR=... -DLUA_LIBRARY=...`. 

If your OS supports it you can also use the provided Makefile:

```sh
## Debian/Ubuntu: install build-essential, pkg-config, and liblua5.5-dev (5.5.1)
## macOS/Homebrew: install pkg-config and Lua 5.5.1. Set LUA_PKG if needed
make
make test
./build/moonlet --module-dir ./build/modules examples/demo.lua
```

## Run a Lua script or application folder

```sh
./build/moonlet examples/demo.lua
./build/moonlet examples/sample_app
./build/moonlet examples/sample_app arg1 arg2
./build/moonlet --module-dir /my/native/modules examples/sample_app
./build/moonlet --module-dir /first --module-dir /second myscript.lua
```

If the target is a directory, it runs that directory's `main.lua`.

## Live REPL

Start a live Lua REPL:

```sh
./build/moonlet
```

Then type one line at a time:

```lua
g = require("greeter")
= g.hello("Lua")
m = require("mathx")
= m.square(9)
.quit
```

Or load a library inside any Lua script, **after the host has already started**:

```lua
host.add_module_dir("./build/modules")
local greeter = require("greeter")
local filepath = assert(package.searchpath("mathx", package.cpath))
local mathx = host.load("mathx", filepath)
print(greeter.hello("extensions"), mathx.square(4))
```

Other options:

```sh
./build/moonlet -e 'print(_VERSION)'
./build/moonlet --help
```

## Inspect modules and search paths

From the REPL or any Lua script:

```lua
host.show_modules()                  -- print a sorted list of loaded modules
host.show_paths()                    -- print package.path and package.cpath

local names = host.modules()         -- sorted array of loaded module names
for _, name in ipairs(names) do print(name) end

local info = host.module_info("greeter")
print(info.loaded, info.value_type)
print(info.native_path)             -- exact file if loaded with host.load()
print(info.native_candidate)        -- file currently found by package.cpath
print(info.lua_candidate)           -- file currently found by package.path
```

`host.modules()` reflects Lua's `package.loaded`, including standard Lua
libraries and any modules loaded through `require()`. For modules loaded
through `host.load(name, path)`, `host.native_paths[name]` records the exact
file passed to the loader. A search-path *candidate* is not guaranteed to be
the binary originally loaded by `require()`. The search path or files may
have changed since the module was loaded.

TLDR: Is still lacks safety/sandbox stuff to ensure that some random module
doesn't steal you pics.

## Add a new native plugin

Save a new source file as `modules/<name>/foo.c`:

```c
#include <lua.h>
#include <lauxlib.h>

static int twice(lua_State *L) {
    lua_Number x = luaL_checknumber(L, 1);
    lua_pushnumber(L, x * 2);
    return 1;
}

int luaopen_foo(lua_State *L) {
    const luaL_Reg functions[] = { {"twice", twice}, {NULL, NULL} };
    luaL_newlib(L, functions);
    return 1;
}
```

Compile it as a shared module, without embedding a private copy of Lua into
the plugin. On Linux/macOS, this Makefile pattern rule works:

```sh
make build/modules/foo.so
```

And in the running host:

```lua
local my = require("foo")  -- if plugin dir is registered
print(my.twice(21))            -- 42
```

For now my recomendation, given the structure of this repo and the compilation
process, modules should be comprised of a single `.c` file and at most include
single header libs. Building differently is obviously possible but for now i
can't be bothered with making a more complex setup.

> [!Warning]
> For Windows... i haven't yet tested :D
