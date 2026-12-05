-- Usage: moonlet --module-dir <modules> tests/find_test.lua <repo root>
local root = arg[1] or "."
local examples = root .. "/examples"
local find = require("find")

local function same(a, b)
    if #a ~= #b then return false end
    for i = 1, #a do if a[i] ~= b[i] then return false end end
    return true
end

-- find_file: recursive, sorted, substring on basename
local lua_files = assert(find.find_file(examples, ".lua"))
assert(same(lua_files, {
    examples .. "/demo.lua",
    examples .. "/sample_app/helper.lua",
    examples .. "/sample_app/main.lua",
}))
assert(same(find.find_file(examples, ".lua", { max_depth = 0 }), { examples .. "/demo.lua" }))
assert(same(find.find_file(examples, "main"), { examples .. "/sample_app/main.lua" }))
assert(same(find.find_file(examples, "ELPER.LUA", { ignore_case = true }),
    { examples .. "/sample_app/helper.lua" }))
assert(#find.find_file(examples, ".lua", { limit = 2 }) == 2)
assert(#find.find_file(examples, ".nope") == 0)

local missing, err = find.find_file(root .. "/does-not-exist", "x")
assert(missing == nil and err:match("not a directory"))

-- find_in_files: plain substring
local hits = assert(find.find_in_files(examples .. "/sample_app", "require("))
assert(#hits == 2)
assert(hits[1].path == examples .. "/sample_app/main.lua" and hits[1].line == 2)
assert(hits[1].column == 16 and hits[1].text:match('^local helper'))

-- include filter, ignore_case, single file root
assert(#find.find_in_files(examples, "ENTRYPOINT", { ignore_case = true, include = "main.lua" }) >= 1)
assert(#find.find_in_files(examples, "ENTRYPOINT") == 0)
local single = assert(find.find_in_files(examples .. "/sample_app/main.lua", "assert"))
assert(#single == 2 and single[1].path == examples .. "/sample_app/main.lua")

assert(not pcall(find.find_in_files, examples, ""))
assert(not pcall(find.find_file, examples, "x", { max_depth = "x" }))
print("find tests passed")
