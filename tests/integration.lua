assert(type(host) == "table")
assert(type(host.load) == "function")
assert(type(host.add_module_dir) == "function")
assert(type(host.add_lua_dir) == "function")
assert(type(host.modules) == "function")
assert(type(host.module_info) == "function")
assert(type(host.show_modules) == "function")
assert(type(host.show_paths) == "function")

-- The library is loaded dynamically through package.cpath and require.
assert(package.loaded.greeter == nil)
local greeter = require("greeter")
assert(greeter.hello() == "Hello, world!")
assert(greeter.hello("Ada") == "Hello, Ada!")
assert(greeter.add(2, 3) == 5)
assert(host.load("greeter", "./does-not-exist.so") == greeter)

-- An exact path can be loaded even when it is not on package.cpath.
assert(package.loaded.mathx == nil)
local mathx_path = assert(package.searchpath("mathx", package.cpath))
local mathx = host.load("mathx", mathx_path)
assert(mathx.square(7) == 49)
assert(mathx.clamp(12, 0, 10) == 10)
assert(mathx.clamp(-2, 0, 10) == 0)
assert(require("mathx") == mathx)
local info = host.module_info("mathx")
assert(info.name == "mathx" and info.loaded and info.value_type == "table")
assert(info.native_path == mathx_path)
assert(info.native_candidate ~= nil)
assert(host.module_info("not_yet_loaded").loaded == false)
local found = {}
for _, name in ipairs(host.modules()) do found[name] = true end
assert(found.mathx and found.greeter and found.package)

local ok, err = pcall(host.load, "does_not_exist", "./missing-plugin.so")
assert(not ok and type(err) == "string")
assert(package.loaded.does_not_exist == nil)

ok, err = pcall(host.load, "invalid/name", mathx_path)
assert(not ok and err:match("invalid module name"))

local ok2 = pcall(mathx.clamp, 1, 10, 0)
assert(not ok2)
print("integration tests passed")
