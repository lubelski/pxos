-- A pattern that takes Lua's matcher a very long time, in C, where the
-- count of Lua's own steps does not reach.
name = "Bad: match"
function view()
  return screen { big { string.find(string.rep("a", 60), string.rep("a-", 25) .. "b") or 0 } }
end
