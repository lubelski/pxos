-- Expenses: what those on the list come to, at its foot.
function footer()
  local sum = 0
  for r in records() do
    if not (r.claimed and pref.total == "Not claimed") then sum = sum + (r.amount or 0) end
  end
  return string.format("Total %.2f", sum)
end
