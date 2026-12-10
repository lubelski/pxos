-- Expenses: what those showing come to, at the list's foot.
function footer()
  local sum = 0
  for r in records() do sum = sum + (r.amount or 0) end
  return string.format("Total %.2f", sum)
end
