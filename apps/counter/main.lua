-- Counter: a number, and buttons that change it by Preferences' step.
name = "Counter"
prefs = { { key = "step", label = "Step:", choices = { "1", "5", "10" } } }
state.n = state.n or 0

local function add(sign)
  return function() state.n = state.n + sign * pref.step end
end

local function reset() state.n = 0 end

function view()
  return screen {
    menus = { { "Options", { "Reset", reset } } },
    big { state.n },
    buttons { { "−", add(-1) }, { "+", add(1) } },
  }
end
