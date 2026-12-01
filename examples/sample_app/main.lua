-- Run `moonlet examples/sample_app` without naming main.lua.
local helper = require("helper")   -- found beside main.lua
local greeter = require("greeter") -- found in default/explicit module dirs
assert(greeter.hello(helper.name) == "Hello, folder entrypoint!")
assert(arg[0]:match("main.lua$"))
print("folder entrypoint passed")
