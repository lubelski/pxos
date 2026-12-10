-- A loop in C that nothing counts, made for this: only the device can end
-- it, by ending the task Lua runs on.
name = "Bad: stuck"
function view() uncounted() end
