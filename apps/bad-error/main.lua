-- Goes wrong when its button is tapped.
name = "Bad: error"
local function tap() total = nothing + 1 end
function view() return screen { big { "Tap" }, buttons { { "Tap", tap } } } end
