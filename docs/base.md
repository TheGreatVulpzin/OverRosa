# The base of OverRosa

OverRosa starts from the game code of OpenSubRosa24 at the tag `v0.3.1` (commit `999b24b`). The files came in as one snapshot, with no history of the base. The remote `upstream` points to OpenSubRosa24, so a fix comes in with `git fetch upstream` and `git cherry-pick`.

## What changed in the import

- The executables have the name `overrosa_client_native*` (they were `opensubrosa_client_native*`). The project is `OverRosa` in `CMakeLists.txt`. The CMake targets keep their old names.
- The title of the window and the text of the main menu say "OverRosa".
- `README.md`, `CLAUDE.md`, `CONTRIBUTING.md`, `SECURITY.md` and `LICENSE` are the OverRosa versions. The base versions of three of them are `docs/base-README.md` and `docs/base-CLAUDE.md`. The rules of `docs/base-CLAUDE.md` for building, testing and writing code still apply to the code that comes from the base.
- The wire protocol document of the game is `docs/game-protocol.md` (it was `docs/protocol.md`). `docs/protocol.md` is the OverRosa API.
- `.gitignore` is the one of the base, plus `overrosa/cache/`, `overrosa/mods/` and `config.txt`.
- The settings file stays `config.txt`, so a player can use the same settings as with OpenSubRosa. The folders `overrosa/cache` and `overrosa/mods` hold the new files (they come with M3).

## What stays as it was

The code, the data files, the tools and the tests of the base are not changed, except for the names above. The server target and the verification tools are still here, because the client build and the smoke test use them. A later step may remove what OverRosa does not need.

## The release workflow

`.github/workflows/release.yml` still makes the packages of the base (a server zip and a client zip with the base names). It runs only when a tag is pushed. Change it before the first OverRosa tag (milestone M7).

## Take a fix from the base

```bat
git fetch upstream
git log upstream/main --oneline
git cherry-pick <commit>
```

A fix of a shared parser goes to OpenSubRosa24 first. Check that the files that the fix changes did not move in OverRosa before the cherry-pick.
