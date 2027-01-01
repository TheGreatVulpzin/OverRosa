# CLAUDE.md

OverRosa: the Sub Rosa client that loads assets from the server. Plan: `docs/plan.md`. API draft: `docs/protocol.md`.

**Language:** everything in the repo is English (code, comments, docs, commit messages). Chat with the owner in Portuguese (BR).

**Comments and docs:** ASD-STE100 style. Short sentences, active voice, simple words. No emojis. No dashes as punctuation. Comments say why, and describe the code only, never the process.

## Rules

- **Study the prior art before you design.** Before a slice gets its design or a new format, look at how other projects solved it: modding systems and file formats of other games, GDC talks and postmortems, open source engines, and scientific papers (for example on skinning, animation, mesh simplification, sandboxing and networking). Search wide first, then narrow. Wide means other kinds of games and software (virtual worlds, social games, engines of other genres), other fields (robotics, film, graphics research) and the papers behind the common method. Narrow means the exact engine or format. Do not stop at the first engine that has the same feature. Write what you found and why you chose it (a short list with the links) in the section of the slice in `docs/modular.md`. Prefer a pattern that is already proven and standard over a new one, and say so when OverRosa differs.
- **Design for the long term, not for the fastest path.** The game has no players yet. Only the owner and Claude use it, so a change of a protocol, a file format or an API costs nothing today and costs much after version 1.0. Choose the clean design that will last, with names that say what a thing is and with room for the plans that are already written. Do not choose a design only because it is cheap, or because it keeps an old client working. Until version 1.0 is the cheapest time to get every format right. A packet or a chunk that needs a rework in two years is a defect of the design. Before a format is built, search wide, check that more than one kind of entity may need it (humans, items, objects), and show the layout to the owner.
- **Keep the plan current.** `docs/modular.md` is the plan. Its status table (section 4) is the one place that says what is built and what is missing. In the same commit as the work, update that row, fix a line of a slice that is no longer true, and move a note that went stale to `docs/modular-history.md` or delete it. A change of the API of the host also needs a line in `docs/changes-for-hosts.md`. Before you start a slice, check its section against the code: the plan has been wrong before.
- **Names that a modder writes (keys, events, record types) use the usual words of games.** Look first at what other games and engines call it (`action`, `target`, `lifetime`, `use_action`). A key is a noun that says what the value is, never a loose word such as `do`, `who`, `with`, `in` or `to`. One word has one meaning in all types. `type=` already says the subject of a section, so do not repeat it (`max_distance` in `type=sound`). Add a prefix only for a second subject in the same section (`sound_volume` in `type=effect`, `light.red.range` in `type=vehicle`). When a word alone does not say its use, change the word (`attach_point=muzzle`, not `point=muzzle`). Read `docs/mod-design.md` (section 2) and the full list in `docs/mod-keys.md` before you add a key, and show new names to the owner in a table (current, proposal, reason) before you use them.
- **Messages of the program (errors, warnings, logs) use the usual words of developers.** Write `effect "nail_shoot" not found`, not "there is no effect nail_shoot". The simplified English of the docs is not for these texts. For a message about a mod, use `src/common/mod_message.c` and do not write the text by hand. The form is in `docs/pack.md` (The messages).

- A server never sends native code (C, a DLL, an executable, bytecode) or an arbitrary file. It sends only data for slots of the fixed table, with limits, and scripts as text that run in the sandbox of S8 (`docs/modular.md`, section 8).
- A server without OverRosa support must keep working. No change in the vanilla UDP packets.
- A file from a server is not trusted. Every parser checks each count and size against its buffer.
- Never version the original executables or game data. Never copy `config.txt` or recordings into docs or commits.
- No tool attribution in commit messages.
- Work on a branch, open a pull request, wait for green CI, merge with a merge commit. Ask the owner before each push, tag, release and pull request. The owner writes the tag text.
- Run commands over 1 minute in the background.
- Delete a folder or branch only after you list it and check it.
- The base is OpenSubRosa24 (remote `upstream`). Take fixes from it by cherry-pick or merge.

## Lessons for test runs

Each line here cost time once. Read them before you run the smoke tool or the benchmark.

- Run on the original map: `--game work/orig_game`. The default test folder has another map, and a camera there can end inside a building.
- Say that a background job runs only after you read its first log line. A command chain that fails at the start ends in seconds and prints nothing useful.
- Do not delete a folder where a shell has its working directory. Go to the repository root first. The delete then says "Device or resource busy".
- After a change in `src/standalone/client_smoke_script.inc` run `touch src/standalone/client_smoke.c` before the build. The build does not track `.inc` files.
- The output folder of a run must be inside the project. `%TEMP%` and `C:\svnt` do not work in this sandbox: the game cannot write there and stops with "screen manifest open". The whole path of a capture must stay under 260 characters, the limit of Windows for a program with no long path support. The smoke driver takes a folder name of 800 characters, so the project path is no longer the problem.
- Use `robocopy` through `cmd` with backslashes. In Git Bash a path with forward slashes fails and prints nothing.
- Run `tools/smoke_script.py --check` on a scene first. A line has at most 160 characters, and a script has at most 256 steps.
- The game has room for 16384 bonds, and a vehicle is about 100. Past the limit `createbond` writes outside its table and the game crashes. The spawn steps stop at 14500.
- A scene must show what it does. Spawn in front of the camera, never change the camera away from the action, and look at a capture of each part before you call the scene done.
- A physics check with the hash needs a quiet PC and more than one run of the original. On some runs the original differs from itself from the first frames, and a mode passes when it equals any original.
- The build does not always track a changed header for the test programs. After a change of a header in `src/common` (for example `wire.h`), run `touch` on `src/common/wire.c`, `src/host/host.c` and `instrumentation/tests/*.c`, then build. Else a test program can mix old and new objects and fail with no clear reason.
- Edit the plan of the benchmark in `tools/benchmark/runlist.txt` and `tools/benchmark/scenes/*.txt`. These are text files and need no build. Only a new step needs a build.

## The three projects

Changes travel in one direction: OpenSubRosa24 (OSR) to OverRosa (OR) to SubVulpes (SVS). Details: `docs/modular.md` (S11), `docs/base.md`, `docs/changes-for-hosts.md`.

- **OSR** is the base game code (remote `upstream`). Its tags, such as `v0.3.x`, are tags of OSR, not of OR. OR has a real merge base with OSR (anchor merge), so `git merge upstream/main` is a normal merge. Run `python -I tools/sync_check.py` before it.
- **OR** is this repository. The host module (`src/host`, and the shared files it needs from `src/common`) is the API that servers take.
- **SVS** is the SubVulpes server (sibling folder `SubVulpes-SVS`, its own repository). It keeps a copy of the host module in `src/overrosa/` with `PIN.txt` (the OR commit and a SHA-256 for each file). It updates the copy with `tools/overrosa/update.ps1`. The plugin API of SVS (Lua) stays manual on purpose.
- One owner for each file. A change of the public API of the host needs a note in `docs/changes-for-hosts.md`. The base patches for the files of the game server come from `tools/export_base_patches.py`.
- Never push or merge in SVS from an OR session. SVS has its own session and its own rules.

## Tools

Run them with `python -I` (use `python -P` for tools that need numpy).

- `tools/gate.py`: runs the steps of the CI on this PC (`--list`, `--job`, `--keep-going`). Do not run it while the game is open.
- `tools/api_snapshot.py`: checks the public API of the host against `docs/api-snapshot.txt`. A break needs a new API version and `--update --allow-break`.
- `test_wire_golden`: exact bytes of the OverRosa packets. A changed byte is a decision.
- `tools/sync_check.py`: tries an update from OSR in a scratch checkout. `tools/base_delta.py --write` makes `docs/base-delta.md`.
- `tools/export_base_patches.py`: patches of the changes of OR in the base files, for SVS.
- `tools/pack_mod.py`, `tools/map_records.py`, `tools/model_split.py`, `tools/dds_encode.py`: the tools for mods (`docs/pack.md`, `docs/mod-keys.md`, `docs/model-convert.md`).
- `tools/smoke_script.py`: runs a text script (`tools/smoke/*.txt`) with the native smoke client and makes PNG captures, so a new capture needs no new build. `--check` tests the grammar. One run at a time: a lock file (`work/smoke_run.lock`) makes a second run stop with exit 2, because two runs share `work/smoke_run`. Never start a run with `&`: the next run would find the first one still alive. `tools/bmp_to_png.py` turns a BMP capture into a PNG. `tools/fuzz_local.py` runs a fuzz target on a PC with no clang.
- `tools/ci/check_repo.py`: rules of the repository. Run it before each commit.

