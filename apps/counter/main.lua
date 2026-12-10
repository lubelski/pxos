-- Counter: a number, and buttons that change it.
name = "Counter"
state.n = state.n or 0

local function add(by)
  return function() state.n = state.n + by end
end

local function reset() state.n = 0 end

function view()
  return screen {
    menus = { { "Options", { "Reset", reset } } },
    big { state.n },
    buttons { { "−", add(-1) }, { "+", add(1) } },
  }
end
