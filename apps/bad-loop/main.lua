-- Never finishes showing its screen.
name = "Bad: loop"
function view()
  local n = 0
  while true do n = n + 1 end
end
