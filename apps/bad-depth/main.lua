-- Lua calling C calling Lua, and so on down: what would use up a stack.
name = "Bad: depth"
local function deep(s) return (string.gsub(s, ".", deep)) end
function view() return screen { big { deep("x") } } end
