# Standalone smoke test

Run this test on Windows with a display and the real OpenGL driver. Run one client at a time.
The driver sends SDL events. Polling wrappers supply keyboard, mouse button and relative motion states.

```powershell
python -I instrumentation/client/smoke.py build/client_test/opensubrosa_client_smoke2.exe
python -I instrumentation/client/test_smoke.py
```

Build the client with `tools/build_client.bat`. Copy its output to a new executable name in `build/client_test`.
Do not replace an executable used as a comparison reference.
After an edit to either `.inc` file, force the compiler to rebuild `client_smoke.c`.
Check that its object file is newer than both includes. Incremental builds can miss these includes on this machine.
The executable must contain the current smoke driver. Older executables cannot produce captures.

Select scenarios after the executable path: `menus play crash buildings level model`.
The default runs all six scenarios. Use `--timeout <seconds>` to set a process limit.

- `menus` opens Options, Voice Options, Start and Join. It captures each main screen, and the tooltips of the two link buttons.
- `play` opens Start, disables network hosting and starts a local round.
  It selects a team and Ready, then waits up to 180 seconds for the player.
  It walks for two seconds, turns with relative mouse input and jumps.
  Insert supplies debug money. The shop supplies a 9mm gun and its magazine when needed.
  The driver selects the gun, loads the magazine with Shift and R, then waits for the active round.
  Four left clicks test pixel changes, sound count increases and ammunition or gun state changes.
  Each missing result fails with a separate message. Sound counts do not prove audible speaker output.
- `crash` captures the building list, then opens the first building and captures the game view.
- `buildings` captures the list, then opens each building and captures its game view and editor.
- `level` captures the demo and level editor. `model` captures the debug model viewer.

The driver reads `GL_BACK` with `glReadPixels` immediately before `SDL_GL_SwapWindow`.
It writes uncompressed 24 bit BMP files without an image library.
Each capture records the black pixel fraction, distinct color count and mean RGB value.
An all-black image or a single-color image fails. The executor checks the saved pixels again.
Open the images to check text, geometry and visual defects that pixel counts cannot identify.

Results use `build/client_smoke/<exe>/<scenario>/`:

- `shots/NN-name.bmp`: framebuffer images.
- `shots.jsonl`: capture metrics. Each complete line survives a client crash.
- `screens.json`: visible menu controls and field values.
- `run.log`: stages, checks and errors.
- `index.md`: image links, metrics and check results.

Each executable also has `summary.json`. The entire output folder is ignored by Git.
The executor restores settings, account files, city data and building files after each process.

Use `--shots main,standing,before-fire,after-fire` to select capture points by name.
The default, `--shots '*'`, selects all points. `play` requires both fire captures.
Use `--output <folder>` to change the root folder.

```powershell
python -I instrumentation/client/smoke.py build/client_test/opensubrosa_client_smoke2.exe menus --compare build/client_test/other.exe
```

Comparison runs the same scenarios in sequence, once per executable.
`comparison.json` records the percentage of different pixels for each matching capture.
Size differences count as 100 percent. Missing captures and image differences produce warnings.
These warnings do not change scenario results. Process failures and invalid captures fail as usual.
The play scenario sets voice chat and push to talk, with V as the key and no mouse binding.
It supplies deterministic microphone samples through the capture imports, without a physical microphone.
It records the voice ring state before and during fire. A fire click that starts voice transmission fails the scenario.
A V press must start transmission. Transmission must stop after the release interval.
The executor restores the settings file after the process ends.

The play captures include `round-before-team`, `round-after-team`, `shop` and `weapon-shop`.
The round screen is a roster with three team columns and a fourth column for observers.
An empty team has no player rows. Its gray panel uses an untextured rectangle.
The driver checks team selection, then opens the shop after the player enters the round.
The play fixture omits the gain key. After exit, the saved file must contain the default gain and all talk settings.
The saved file must use CRLF lines without an extra carriage return.

Use SR_SMOKE_ROUND_ONLY=1 for roster comparisons. This mode ends play after the team captures and does not test fire or voice.

## Native executable and guards

Run the native executable with one command:

```powershell
bash tools/native_test.sh --guard --hidden menus level
```

The script builds the targets, checks the build and runs the scenarios. It stops with exit code 1 when:

- the build prints an error or returns a code other than 0 (`tools/build_native.bat` does the build);
- an executable is older than a source file, so a failed build cannot leave an old executable to test;
- a scenario fails, or a guard fires (see below).

`--hidden` hides the game window. The run takes no screen, no focus and no mouse: the driver supplies the mouse
motion and the keys, and the call that holds the cursor (`SDL_SetRelativeMouseMode`) does nothing in the smoke build.
`--build-only` builds and checks the executables only. Without `--guard` the script tests the normal executable.

The native executable keeps each datum as its own C object. A write past the end of an object changes the
next variable in memory, and the next variable is not the same one as in the first executable.
The guard targets add 256 bytes after each object (`SR_STORAGE_GUARDS`). A thread checks all guards every
millisecond. When a guard changes, the process log has a `GUARD <name> first=<n> last=<n>` line and a
`SAMPLE` line with the address of the main thread and its return addresses. The script maps them to function
names (`tools/re/map_address.py`). The scan repairs the guard, so the next write is reported too.
A guard that fires means a size in `analysis/client_win/group_globals_*.csv` is too small, or an array that the
original executable fills past its end into idle data. Give the real size, or add the object to
`analysis/client_win/native_slack.csv`.

### Tools of the native test

- `tools/build_native.bat <target> ...` builds native targets. Its exit code is 0 only when the build passes.
  The log is `build/native_build.log`. Targets: `subvulpes-client-native`, `-smoke`, `-guard`, `-guard-smoke`.
- `tools/native_test.sh [--guard] [--hidden] [--build-only] [--timeout N] [scenario ...]` builds, checks that the
  executable is current and runs the scenarios (default: `menus level`). Output goes to `C:\svnt\<plain|guard>`
  (`SV_NT_OUT` changes the folder). The folder must be inside the project (the game cannot write to `C:\svnt`), and a whole capture path must stay under 260 characters.
- `src/client/data/*.c` (one file for each system) and `src/include/sr_client_storage.h` are plain source files.
  `tools/re/gen_client_native.py` writes only the lists for `tools/test_client_storage.bat` (size of each object and
  start values against the original executable). The guard build gets its holders and `cl_guards_scan` from
  `instrumentation/client/gen_guards.py`, which `tools/native_test.sh --guard` runs. The files are in `build/guards`.
- `analysis/client_win/native_slack.csv` gives extra bytes to an object that the original code fills past its end.
- `tools/re/map_address.py <exe>.map <file>` turns the `SAMPLE` and `CRASH` addresses of a log into function names.
  Put each `SAMPLE` line on its own line first.
- `SR_SMOKE_HIDDEN=1` hides the window. `SR_NATIVE_SAMPLE=1` prints the main thread once a second in a smoke run.
- `SR_DEBUGIT=1` shows the editors in the main menu. Only the smoke build reads it, and the smoke driver sets it. The normal executable ignores it.

Compare the native executable with the first one on the same scenarios:

```powershell
python -I instrumentation/client/smoke.py build/hook/overrosa_client_native_smoke.exe menus level --compare <other smoke exe>
```

`menus` and the level editor give 0.0 percent of different pixels. The main menu differs by about 0.2 percent
when the two clients have different name texts. The 3D scene of the demo differs in about 90 percent of the pixels
by 1 or 2 levels, even between two runs of the same executable. The color of some cars is random.

Find a layout bug in this order:

1. Run the guard executable. A `GUARD <name>` line names the object and the function that wrote past its end.
2. Give the object its real size in `group_globals_*.csv`, or add it to `native_slack.csv`.
3. Run `python -I tools/re/client_overlap.py` and the address and start-value tests of the generator.

The native executable has no entry hook in its functions. The smoke driver finds the running frame loop
(game, building editor, level editor, model viewer) from the stack of the main thread.
`SR_SAMPLE=1` prints the position of the main thread once a second. The smoke driver clears `SR_SAMPLE`:
use `SR_NATIVE_SAMPLE=1` for a smoke run.

- `windowmodes` changes the window mode and the size in the options menu (see `docs/client/window.md`) and prints one `SMOKE WINDOW` line after each change: the SDL flags, position, window size, drawable size, render size, desktop size and the mouse clip of the system. Each step must give the expected flags, the window size and the frame size. It needs a visible window (no `SR_SMOKE_HIDDEN`).
- `masterip` types an address in the Master Server IP field and applies it. The master server of the game must have that address, and `config.txt` must hold `masterserverip=`.
  `SR_SMOKE_DESKTOP=1` also saves a capture of the whole primary monitor for each step (`desktop/<step>.bmp` in the output folder). The capture shows every window on the screen, so it is off by default, only this scenario uses it, and you must delete the files after you read them. In the two full screen modes the capture can show an old frame (the system does not compose the window), so trust the framebuffer shots and the `SMOKE WINDOW` lines there.
- `playername` types a name with accents, a dead key and a slash in the Player Name field. The options must have the name in its clean form, `config.txt` must hold it before the game ends, and an empty name must keep the old one.
- `keys` changes keys in the Key Bindings menu: a reset, a shared key, Escape, a mouse button and the key of the chat. It changes the push to talk key in the key menu and in the voice menu, and each menu must show the change of the other one. `config.txt` must hold the keys, and the player must walk with the new one. It then takes captures with a view of 90, 120 and 60 degrees in a building and in the street of the demo.
- `joinflood` opens the server list and sends 1600 pongs to the client socket, each from another sender port (`src/standalone/client_smoke_net.c`). The list must stop at its size (1024 servers). Run it with the guard build: a write past the array prints `GUARD cl_data_join_servers`.
- `lanscan` starts a server of this repository on the same computer and opens the server list. The list must find the server with no address typed (`docs/client/lan.md`). The log prints each server with its sender address and each network of the computer with `answered` or `no answer`. Set `SR_SMOKE_LAN_ALL=1` to fail when a network gets no answer.
- `badfiles` writes model files that a hostile server could send into the `model` folder and calls `loadmodelcsm` on each one (`src/standalone/client_smoke_files.inc`): bad magic or version, counts of zero, above the limit or negative, a size that does not match the counts, a not-a-number or infinite float, a triangle index outside the vertices, and names with a folder part. Each bad file must be refused and must leave the model in work as it was. A valid file and the model `data/weapon/ak47.csm` of the game must load. The same scenario writes files of version 2 (chunks, see `docs/m0-facts.md`) with a repeated chunk, a missing chunk, a length past the end of the file, counts that do not match, numbers that are not finite, a vertex number past the vertices and a file over one megabyte. It also checks that the texture coordinates and the shading of a good file reach the model in work. Run it with the guard build.
- `assets` tests the asset layer (`src/common/assets.c`, `src/standalone/client_smoke_assets.inc`). It makes mod folders in `overrosa/mods/`, turns them on and off, and checks which file each slot gives, that a path with no slot is never replaced, that the name lists keep the game names first, that a later mod wins, that a mod with a wrong id, a wrong `min_api`, a `scripts` folder or no manifest is refused, and that the list file `active.txt` works. Then the image, block and model loaders read a file of a mod. It removes `active.txt` at the end.
- `consent` and `consentrefuse` start `overrosa_host.exe` (build/hook, target `overrosa_host`) with two mods, a message and an image, and join it with the Direct IP field. `consent` checks the consent screen (the image, the message, the optional and the required mod, the buttons), a toggle, Remember my choice, the download, the session layer on with 2 mods, Cancel (the session layer off), and a second join that skips the consent screen because the offer was remembered. `consentrefuse` runs the host with the policy `refuse` and checks the screen "You cannot join this server". The host is not a game server, so the client stays on "Connecting..." after the files are in use and the scenario leaves with Cancel. The scenario removes `overrosa/cache` and `overrosa/remember.txt` from the game folder before and after the run.
- `dllmodels` is a local tool, not a test, and the CI does not run it. It maps a DLL that replaces the item models (the path is in `SR_MODEL_DLL`) with `DONT_RESOLVE_DLL_REFERENCES`, so no start code of the DLL runs. It gives the model builder of the DLL the mesh functions of this client and saves each model that the builder makes as `model/dll_<number>.csm` (the number is the model number of the game: 0x20 and up are the items). The files stay in `build/` and are not versioned. They are sample models for the model slots (milestone M3). **They are for internal use only.** They come from a third party DLL, and its author said no to sharing them (2026-12-03). We use them only as local test models, and we will replace them with models of our own. Never commit them, never put them in a release or in a demo mod, and never copy them to another repository until the author says yes. `.gitignore` has a rule for `dll_*.csm` as a second guard. Only run it on a DLL that you trust: the builder is code of that DLL.
- `blockparts` is a local tool for the block parts of S5b. It builds a mod with a model of about 1300 triangles (a sphere, a ring and a spire, with the brick material) and block files of version 3, and a building with one block. It opens the building in the building editor, puts the free camera next to the block and takes four captures, one for each direction. Open the images: the model must stand on the block. Set `SR_SMOKE_PARTS` to a folder with `<name>.csm` files to look at models of your own in place of the built in one. A `<name>.png` beside a model becomes a material of the game with that name (a mod picture in `data/texture` is one), and the part uses it. Set `SR_SMOKE_SCALE` to the size of the parts in cells of the block (0.7 by default). Set `SR_SMOKE_ZOOM` (a factor for the distance of the camera, 1 by default) and `SR_SMOKE_HEIGHT` (the height to look at, as a part of the height of the parts, 0.5 by default) to look closely at a part of a model, such as its head. The four captures look at the middle of the parts from the four sides. A model above 8192 triangles is refused, so the scenario fails at its triangle check.
- `showcase` is a local tool, not a test. It starts the demo, puts the guns, their magazines and the cell phone on the ground in two rows in front of the camera, waits until they settle and takes a capture. Run it with different mods on (`overrosa/mods/active.txt`) to compare the models and the textures of the items.
- `fuzzfiles` changes the bytes of real model and PNG files at random and gives the result to `loadmodelcsm` and `load_png_limited`. `SR_SMOKE_FUZZ_SECONDS` sets the time (60 by default) and `SR_SMOKE_FUZZ_SEED` the seed (the same seed gives the same cases). A crash leaves the last case in the folder (`model/fz_<seed>.csm`), and the log names the last batch of cases (`SR_SMOKE_FUZZ_SKIP=<n>` replays from there). Run it with the guard build, through `tools/fuzz_files.py`.
- `consentmany` runs the host with 8 mods (the most that a host offers). The table of the consent screen has a scroll bar: the scenario clicks the arrow down, the bottom of the track, the arrow up and the top of the track, takes a capture after each, and joins. All 8 mods must be in use after the download. The wheel is not tested.
- `consenturls` gives two files an address on a website that is not GitHub. The host leaves the addresses out, so the client shows no question, the files come from the host, and no file `trusted.txt` exists. It ends with the files in use and leaves with Cancel.
- `consentgame` starts a real game server of this repository with the folder `overrosa/mods` (two mods, a message of the day). The client joins by Direct IP and must get the consent screen, press `Join`, download, join the game with both mods in use, and have no session after it leaves (`server-host.md`).
- `modregistry` is `consentgame` with a third mod that has a new sound and a new picture, and a welcome in `host.ini` (`server-host.md`). The new files must get the first free numbers (47 and 48 for the sounds, 1024 and 1025 for the pictures), the server must play the sound and show the message and the icon by game packets, the client must ignore no packet, and the numbers must be empty after it leaves.
- `rejoinvanilla` is `rejoin` against the same server, with `overrosa=0` in the options of the client: the client ignores the rings, so the host takes it for a client without OverRosa. It must join the game, and the log of the server must say `vanilla client`.
- `consentbad` changes a file of the host after the offer (same size, other bytes). The host does not serve it, and the client must show "Download failed", stay with no mod in use after Try again, and leave with Cancel.
- `rejoin`, `rejoinbuy` and `rejoinworld` start a dedicated server of this repository (`build/hook/opensubrosa_server.exe`, folder `build/smoke_server`, port 27584), join it with the Direct IP field, leave with Esc and E, and start the demo.
  `rejoinbuy` first picks a team, waits for the player, takes the debug money and buys a gun and a magazine (round game). `rejoinworld` runs the server with game type 4 (world game, no shop menu).
  The demo must show its own player with 50000 and a live body. A view that still names the player of the joined game shows the money of that game and no body. Set `SR_SMOKE_DEBUGIT=0` to run without the debug flag.
  The Direct IP field takes no port: the client uses the port of its options, so the server uses the default port.
  Set `SR_SMOKE_STRESS=1` and the player also walks for two seconds, jumps and leaves while in the air.
