-- This script starts without a module loaded; both libraries load on demand.
local greeter = require("greeter")
print(greeter.hello("from native C"))
print("2 + 5 =", greeter.add(2, 5))

-- Load a specific compiled binary while Lua is already running.
local mathx_path = assert(package.searchpath("mathx", package.cpath))
local mathx = host.load("mathx", mathx_path)
print("clamp(12, 0, 10) =", mathx.clamp(12, 0, 10))
assert(require("mathx") == mathx) -- shared package.loaded cache
