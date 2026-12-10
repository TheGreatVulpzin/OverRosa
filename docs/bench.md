# The benchmark

One portable program, `overrosa_bench.exe`. It runs the real game server and the real client, makes the test mods itself, and measures what a number of new files costs. Build it with `tools\bench\build.bat`. The folder `build\bench` then holds the program, `content_limits.h`, `opensubrosa_server.exe` and the client build with the smoke driver (`overrosa_client_native_smoke.exe`). The folder needs no install. The program uses the C# compiler of .NET Framework 4, which is part of Windows.

The folder holds no file of the original game. Do not add one to a commit.

## Where the game data comes from

The client and the server need the data of the game. The program finds it in this order:

1. The option `--game <folder>`. The folder holds `data\city.sbc`, `data\block`, and the files of the client (DLLs, `model`, `sound`, `texture`, `shader`).
2. A folder `game` next to the program.
3. The folder `build\client_test` of the repository.

The program copies the data to its own `work` folder for each test. It never writes in the game folder. The folder of the program must not be deep: the client takes a capture path of 90 characters at most, and the program stops with a message when the path is longer than 80.

## How to start it

- No argument: a small window. It has the counts (items, sounds, textures, models), the seconds, the game folder, a box "Hidden" and a button "Start". The counts start at the limits.
- With arguments, in the console. The exit code is 0 when every test passes, 1 when a test fails, and 2 for a bad option.

| Option | Use |
| --- | --- |
| `--items N`, `--sounds N`, `--textures N`, `--models N` | The counts of the test "counts". Without them the test is "limits": the most that each table holds. |
| `--model-verts N` | The vertices and triangles of each model (8 by default, up to `CONTENT_MODEL_MAX_VERTS`). |
| `--seconds S` | The time of the frame measure, at least 6 (10 by default). |
| `--out FILE` | The log. The default is `bench-<date>.log` next to the program. |
| `--game FOLDER`, `--server-exe FILE`, `--client-exe FILE` | The data and the programs. |
| `--timeout S` | The most time of one client (600 by default). |
| `--headless` | The client window is hidden. |

The limits come from `content_limits.h` next to the program. The program reads the names at run time. The counts of the test "limits" are the free numbers of each table, never more than `CONTENT_REGISTRY_MAX`.

## What it does

Two tests run, each with a new server and a new client:

1. `baseline`: one sound, one picture and one model. A host with no file offers nothing and the client shows no consent screen, so this is the smallest offer.
2. `limits` (or `counts`): the counts above.

Each test makes a mod `bench.mod` with files that pass the rules of `media_check.c`, starts the server (one status line every 5 seconds, `SV_STATUS_MS`), starts the client with the scenario `bench` (`client_smoke_bench.inc`), and waits. The client takes the offer, joins, waits 3 seconds, and records the frames for the seconds of the option.

## What it measures

- Join time: from the click on Join to the game screen.
- Frame time of the client: the average, the 95th and 99th percentile and the worst value, in microseconds. `work` is the time of a frame without the wait of the swap. `interval` is the time between two swaps.
- Tick time of the server: the average and the worst value, with a player in the game and without one (`Server status` line of the server).
- Memory: the peak private bytes and the peak working set of the client and of the server.
- The numbers of entries that the client holds in each registry.

## What a test checks

A test passes when: the client ends, the client does not crash, the client joins and runs, the server is alive, the registries hold as many entries as the mod has files, and the server reports its ticks with a player. The program sets no limit on a time or a size. Read the numbers and compare the two tests.

## What it cannot do yet

- Items. No mod can add an item before slice S3. The option `--items` is accepted and the log says it is not tested. The memory numbers include the item table of the size of `CONTENT_ITEM_TYPES`.
- The client is the build with the smoke driver. It is the same game code plus the driver.
- The time of the join is mostly the game, not the network. With batches, open connections and 6 threads, the files of the test "limits" (5612 files) come in a few seconds, and the rest of the join is the work of the game for each file.

## The log

The log has the machine (CPU, logical processors, RAM, OS, graphics driver), the settings and the limits file, each test with its checks (pass or FAIL) and its numbers, and the result. A crash shows as a failed check with the line of the crash. The folder `work\t1`, `t2` holds the logs of the server and of the client.
