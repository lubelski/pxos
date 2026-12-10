-- Takes memory until there is none.
name = "Bad: memory"
function view()
  local t = {}
  while true do t[#t + 1] = string.rep("x", 1000) .. #t end
end
