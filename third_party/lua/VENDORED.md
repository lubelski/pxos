# Vendored Lua

The core of Lua and four of its libraries (base, string, table, math),
copied unchanged from an official release, for the host tests and the
simulator. The firmware does not compile these files.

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

None.
