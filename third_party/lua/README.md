# Lua

This is Lua 5.5.1 with two patches. The scripts of the mods run in it (`src/script`, plan in `docs/modular.md`, section 8). SubVulpes takes the same folder.

- Source: <https://www.lua.org/ftp/lua-5.5.1.tar.gz>, SHA-256 `1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce`.
- License: MIT, copyright Lua.org, PUC-Rio. The text is at the end of `src/lua.h`.
- Not here: the programs `lua` and `luac`, and the libraries `io`, `os`, `debug` and `package`.

Do not change a file of `src` alone. `tools/lua_vendor.py` takes the patches off and compares each file with `ORIGINAL.sha256`, and the CI runs it. After a change run `python -I tools/lua_vendor.py --write ORIGINAL`, where `ORIGINAL` is the folder `src` of the archive.

## 1-fixes.patch

The corrections of the Lua authors for the faults that <https://www.lua.org/bugs.html> lists after 5.5.1, up to December 2026. Two of the twelve are not here:

- The exponent of a hexadecimal number: it is only in builds that do not use the C library to read a number.
- The finalizer that closes a file: scripts have no files.

A new release of Lua 5.5 replaces this patch.

## 2-overrosa.patch

| Change | Why |
| --- | --- |
| A state counts steps: each call, each jump back in a loop, each token of the compiler. New calls `lua_setworkf`, `lua_setwork`, `lua_getwork` and `lua_spendwork` | A hook does not run inside a C function or a finalizer, and it makes a script slower. After the limit each step fails, so a `pcall` cannot hide the error |
| The error of the limit calls no message handler | The handler is a function too, so it would fail again and again |
| Long functions spend steps for their length: patterns, plain search, `table.move`, `table.insert`, `table.remove`, `table.concat`, `table.unpack`, `table.sort`, `next`, `string.rep`, `string.pack`, `string.format` of a long number, `utf8`, the compare of long texts, a chain of `__index` | One call can take seconds |
| A table with weak keys holds its values | With the original rule, one collection of 1.8 MB took 12 seconds, and nothing can stop a collection. Now it takes 8 ms. The price: a value that leads to its own key keeps the pair while the table lives |
| A table never gets a finalizer, and `setmetatable` refuses `__gc` | A finalizer runs outside the limits |
| `tostring` and `string.format` show no address | An address helps an attack on the memory |
| Two long keys with different hashes are different with no compare | A chain of keys that differ only at the end was slow |
| A text over 1024 bytes is not a number | The search of the first digit has no limit |
| The stack has at most 100000 places, and it was 1000000 | A copy of the arguments stays short |
