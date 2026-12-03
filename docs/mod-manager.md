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
- At most 8 mods can be on. The ninth stays off and the screen says so.
- A mod with a problem cannot be turned on. The problems are: no `mod.ini` (or it is too big), a manifest that is wrong (the `id` is not the name of the folder, or a field is not allowed), a `min_api` above the one of the client, and a `scripts` folder.
- The panel `DETAILS` shows the mod that was selected last: the name, the version, the id, the number of files with their size, and the status.
- Each toggle writes `active.txt`, loads the local mods again (`asset_core_mods_load`) and reads the changed files again (`asset_reload_changed`, `world_reload_changed`). The files of the game are never changed.
- The screen does not copy, move or delete a mod. A mod comes into the folder by hand.

## The websites

The tab `Trusted Websites` lists the hosts that the client may download from: the hosts of the default list (`Built in`) and the hosts that the player added (`Added by you`, from `overrosa/trusted.txt`). The button `Remove` takes an added host off the list. A host of the default list has no button. The question about websites of the join (`consent-screen.md`) adds hosts to this list, with the answer `Yes and remember my choice`.

## Tests

- `test_cache.c` has 22 checks for the manager: the order of the list, the problems, the files and the size, the toggles, the limit of 8, the file that is written, a file with more than 8 names, a write that fails and a missing disk.
- The smoke scenario `modmanager` opens the screen from the main menu with three local mods, turns two of them on and off, checks the count in the asset core, checks that the toggle of the mod with scripts is disabled, opens the other tab, and opens the screen again to see that the list was kept. The scenario `consentsources` opens it from the title `CLIENT MODS`.
