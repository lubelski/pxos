-- Clock: the time large, the date under it.
name = "Clock"

local menus = { { "Options", { "Set Time…", system.set_time }, { "Set Date…", system.set_date } } }

function view()
  local now = clock()
  if not now then
    return screen { menus = menus, big { empty = { "The clock is not set.", "Options > Set Time… sets it." } } }
  end
  return screen { menus = menus, big { now.time, unit = now.ampm, caption = now.date } }
end
