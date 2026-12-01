# Contributing

Bug reports and pull requests are welcome. Read [docs/plan.md](docs/plan.md) first: it says what OverRosa does and in which order.

## Bug reports

Open an Issue. Say what you did, what you expected and what happened. Add the log of the game.

## Pull requests

- For a big change, open an Issue first.
- Write code, comments and docs in English.
- Keep comments short. Say why the code does something, not what the code already shows.
- A parser that reads a file or a packet from outside checks every count and size against its buffer. Add a test with a bad file.

## Where a change goes

OverRosa has the game code of [OpenSubRosa24](https://github.com/TheGreatVulpzin/OpenSubRosa24) as its base (the remote `upstream`).

- A security fix or a crash fix in code that both projects share goes to OpenSubRosa24 first. OverRosa takes it from there.
- A new feature, the handshake, the asset layer, the cache and the consent screen stay here.

## Build and test

The client (Windows, x86). The result is `build\hook\overrosa_client_native.exe`:

```bat
tools\build_native.bat subvulpes-client-native
bash tools/native_test.sh --hidden menus level
```

The test runs the client in a hidden window and fails when a scenario fails or the build is old. Add `--guard` to find a write past the end of a data object. The smoke test needs the game files in `build/client_test` (see [docs/client/smoke.md](docs/client/smoke.md)).

The documents of the base project are in `docs/`. The wire protocol of the game is in [docs/game-protocol.md](docs/game-protocol.md). The OverRosa API is in [docs/protocol.md](docs/protocol.md).
