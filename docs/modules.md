# Modules (built in this repo)

## find

Recursive file and content search. Results are sorted by path.
Very basic, no regex shenanigans.

```lua
local find = require("find")

-- Paths whose basename contains a substring
local files = find.find_file("src", ".c")

-- Lines containing a substring
for _, m in ipairs(find.find_in_files("src", "TODO", { include = ".c" })) do
    print(m.path, m.line, m.column, m.text)
end
```

Options (all optional):

| Option        | File or Dir? | Description                                         |
| ------------- | ------------ | --------------------------------------------------- |
| `max_depth`   | both         | Directory levels to descend, `0` is root only       |
| `hidden`      | both         | Include dot/hidden entries (default `false`)        |
| `ignore_case` | both         | Case-insensitive matching                           |
| `limit`       | both         | Stop after this many results                        |
| `include`     | files        | Only search files whose basename contains this text |
| `binary`      | files        | Also search files containing NUL bytes              |

`find_in_files` also accepts a single file as root. On a missing or invalid
root both functions return `nil, message`. Symlinked directories are not
followed.
