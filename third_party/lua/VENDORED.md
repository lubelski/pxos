# Vendored Lua

The core of Lua and four of its libraries (base, string, table, math),
copied from an official release with the patches below, to run card apps'
scripts (`src/ui/script_vm.h`). The firmware compiles these files; the host
tests and the simulator link them as a library
(`scripts/build_lua_host.sh`).

- Upstream: https://www.lua.org/ftp/lua-5.4.9.tar.gz
- Version: 5.4.9
- SHA-256 of the release archive, as lua.org publishes it:
  `2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6`
- License: MIT. See `LICENSE` in this folder, which is the notice at the
  end of `lua.h`.

Left out: the libraries that reach outside a script (`liolib.c`,
`loslib.c`, `loadlib.c`, `ldblib.c`), `linit.c` (which opens them),
`lcorolib.c`, `lutf8lib.c`, and the `lua` and `luac` programs. `lauxlib.c`
can open a file (`luaL_loadfilex`), but no script can call it.

## Local patches

Each is marked `PxOS` in the source.

- `lstrlib.c`, `ltablib.c`: loops in C that the VM's count of steps does
  not reach call `pxos_lua_work()` (`src/ui/script_vm.cpp`): a pattern's
  match, a plain find, `table.insert` and `table.remove` moving entries,
  and a sort's comparisons.
- `lstrlib.c`: `string.rep` of nothing returns at once.
- `luaconf.h`: `LUAI_MAXCCALLS` and `MAXCCALLS` are 60, not 200, for the
  stack a script gets.
