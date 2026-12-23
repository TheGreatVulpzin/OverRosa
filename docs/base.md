# The base of OverRosa

OverRosa starts from the game code of OpenSubRosa24 at the tag `v0.3.1` (commit `999b24b`). The files came in as one snapshot, with no history of the base. The remote `upstream` points to OpenSubRosa24, so a fix comes in with `git fetch upstream` and `git cherry-pick`.

## What changed in the import

- The executables have the name `overrosa_client_native*` (they were `opensubrosa_client_native*`). The project is `OverRosa` in `CMakeLists.txt`. The CMake targets keep their old names.
- The title of the window and the text of the main menu say "OverRosa".
- `README.md`, `CLAUDE.md`, `CONTRIBUTING.md`, `SECURITY.md` and `LICENSE` are the OverRosa versions. The base versions of two of them are `docs/base-README.md` and `docs/base-CLAUDE.md`. The rules of `docs/base-CLAUDE.md` for building, testing and writing code still apply to the code that comes from the base.
- The wire protocol document of the game is `docs/game-protocol.md` (it was `docs/protocol.md`). `docs/protocol.md` is the OverRosa API.
- `.gitignore` is the one of the base, plus `overrosa/cache/`, `overrosa/mods/` and `config.txt`.
- The settings file stays `config.txt`, so a player can use the same settings as with OpenSubRosa. The folders `overrosa/cache` and `overrosa/mods` hold the new files (they come with M3).

## What stays as it was

The code, the data files, the tools and the tests of the base are not changed, except for the names above. The server target and the verification tools are still here, because the client build and the smoke test use them. A later step may remove what OverRosa does not need.

Lines that OverRosa keeps and the base removed (keep them in a merge of the base):

- The "Music Volume" slider of the options menu (`src/client/menu/front.c`). OpenSubRosa24 removed it (pull request 12) because the game has no music. OverRosa keeps it for a later music of a mod. A comment above the two lines says so, and the merge will stop at a conflict there.
- The accents of the Player Name (`src/client/menu/front.c`, `docs/client/start.md` and the smoke scenario `playername`). OpenSubRosa24 takes ASCII letters only, because its packets carry 7 bits for each letter.
- The switch `oldsolver` (`src/client/setup/ab_switch.h`, `bonds_reference.c`). OpenSubRosa24 does not have it.
- The files of the release (`release.yml`, `make_release_notes.ps1`, `release-notes.md`, their test and `docs/release.md`). They name the packages of OverRosa and the SDK. OpenSubRosa24 has shorter notes since version 0.4.0: a link to the Quick Start in place of the list of downloads. Take that form when the README of OverRosa has a Quick Start.

Files of the base that OverRosa does not take: `README.pt-BR.md` (it is about OpenSubRosa) and `.github/ISSUE_TEMPLATE/compat-difference.yml` (OverRosa differs from the original game on purpose).

Look at the lines that a merge joins with no conflict too. When both sides add the same check a few lines apart, git keeps both. In a packet reader a field that is read two times moves all the fields after it. Compare the number of reads in each reader before and after the merge.

## The release workflow

`.github/workflows/release.yml` still makes the packages of the base (a server zip and a client zip with the base names). It runs only when a tag is pushed. Change it before the first OverRosa tag (milestone M7).

## Take a fix from the base

The import had no history of the base, so a merge had no common ancestor. Since 2026-12-14 the history records the tag `v0.3.1` of OpenSubRosa24 as a parent (a merge with the strategy `ours`, which changed no file). The merge base of OverRosa and `upstream/main` is now a real commit, and a merge is a normal three way merge:

```bat
git fetch upstream
git log HEAD..upstream/main --oneline
git merge upstream/main
```

Run `python -I tools/sync_check.py` first: it fetches `upstream`, lists the new commits, shows which of them touch a file that OverRosa changed (`docs/base-delta.md`, made by `tools/base_delta.py --write`), and tries the merge in a scratch checkout, so you see the conflicts before you start. Then do the merge on a branch of its own, and build and test before the merge commit. Where a file conflicts, check first if OverRosa already has the same fix in a wider form: the shared rules of `media_check.c` and `name_rules.c` replace the checks that the base has in the readers (the first merge, with the hardening of the file readers, took the side of OverRosa in 12 files for this reason). A function that the base adds and OverRosa already has in a shared file gives a duplicate symbol at link time. Keep one, in the shared file. A fix of a shared parser still goes to OpenSubRosa24 first. Do not use a cherry-pick for a fix that the merge can take, because a cherry-pick makes a second copy of the commit and the next merge conflicts with it.
