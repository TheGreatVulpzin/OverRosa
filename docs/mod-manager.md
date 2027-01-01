# The Mod Manager

The Mod Manager is the screen of the mods of the player and of the websites that the player trusts. The code that finds the mods and writes the list is `src/client/overrosa/mod_manager.c`. It has no dependency on the game and reads the disk through a `CacheFs` (`asset_cache.h`), so `instrumentation/tests/test_cache.c` tests it on a fake disk. The screen is `src/client/menu/mod_manager_menu.c`.

## Where it opens

- The button `Mod Manager` of the main menu. It is above `Voice Options`.
- The title `CLIENT MODS` of the panel of the consent screen.
- The button `Mod Manager` in the middle of the bottom row of the info screen, when the player has mods that are on.

## The mods

A mod is a folder under `overrosa/mods` with a `mod.ini`. The file `overrosa/mods/active.txt` lists the ids of the mods that are on, one for each line (a line that starts with `#` or `;` is a comment). The order of the file is the order of the layers: when two mods have the same file, the last mod wins.

- The screen lists the mods that are on first, in the order of the layers, then the other mods by name. Each row has a toggle, the name, the version and the status. The status has three words: `On`, `Off` and `Has errors`. The screen does not say what the error is.
- A mod that is turned on goes to the end of the mods that are on, so it wins over the others.
- At most 16 mods can be on. One more stays off and the screen says so.
- A library (`library=true` in `mod.ini`) is not in the list. It loads by itself when a mod that is on needs it, and then it takes one of the 16 places.
- A mod with a problem cannot be turned on. The problems are: no `mod.ini` (or it is too big), a manifest that is wrong (the `id` is not the name of the folder, or a field is not allowed), a `format` above the one of the client, and a `scripts` folder.
- The panel `DETAILS` shows the mod that was selected last: the name, the version, the id, the number of files with their size, and the status.
- Each toggle writes `active.txt`, loads the local mods again (`asset_core_mods_load`) and reads the changed files again (`asset_reload_changed`, `world_reload_changed`). The files of the game are never changed.
- The screen does not copy, move or delete a mod. A mod comes into the folder by hand.

## The websites

The screen has no list of websites. The client downloads from the four hosts of GitHub only, and the player cannot change that (`client-fetch.md`). Versions before 0.2 had a tab `Trusted Websites` and the file `overrosa/trusted.txt`: the client ignores that file now.

## Tests

- `test_cache.c` has 22 checks for the manager: the order of the list, the problems, the files and the size, the toggles, the limit of 16, the file that is written, a file with more names than the limit, a write that fails and a missing disk.
- The smoke scenario `modmanager` opens the screen from the main menu with three local mods, turns two of them on and off, checks the count in the asset core, checks that the toggle of the mod with scripts is disabled, opens the other tab, and opens the screen again to see that the list was kept. The scenario `consentsources` opens it from the title `CLIENT MODS`.
