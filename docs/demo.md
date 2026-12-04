# The demo

The demo is a set of mods, a host with ready profiles and two zips. It lets a person test OverRosa without a game server. `tools/demo.py` makes all of it.

## What it holds

Every file of the demo mods is made by code. No file of the game is copied into a mod. A mod that changes the game uses the name of a slot and a picture or a tone that the script draws, with the size of the original picture.

| Mod | Kind | What it does |
| --- | --- | --- |
| `demo.core` | real, required | A new floor texture (`data/texture/greycarpet.png`). |
| `demo.cash` | real, optional | Pink notes (`texture/cash_*.png`). |
| `demo.bricks` | real, optional | Purple bricks (`data/texture/redbricks.png`). |
| `demo.beep` | real, optional | A tone in place of the reload sound (`sound/reload01.wav`). |
| `dummy.m1` to `dummy.m8` | dummy | Files that no slot uses. The last one is required. They fill the table of the consent screen. |

## The profiles of the host

| Profile | The host | What to look at |
| --- | --- | --- |
| `normal` | accepts, 4 mods | The consent screen, the download, the cache, the second join. |
| `many` | accepts, 8 mods | The scroll bar of the table (6 rows are in view): the two arrows, the track, the thumb and the wheel. |
| `refuse` | refuses | The screen "You cannot join this server". |
| `ignore` | gives no mod | The client joins with the game files. |
| `urls` | accepts | A file on a website that the client does not trust: the question about it. The bricks have their own picture. The question only shows for files that the client must download, so a client that already has the bricks of `normal` in its cache is not asked. |
| `tamper` | accepts | A file changes on the disk after the offer. The host does not serve it, and the client shows "Download failed" with Try again and Cancel. |

```powershell
python -I tools/demo.py host normal          # the host listens on 127.0.0.1 only
python -I tools/demo.py host many --any      # every address: for a test with other machines
python -I tools/demo.py mods build/demo/m    # only write the mods of a profile
python -I tools/demo.py package              # the two zips, in build/package
```

`overrosa_host.exe` is a tool for tests. It answers one HTTP connection at a time. See `host.md`.

## The zips

`python -I tools/demo.py package` writes two zips in `build/package/`. The option `--host-address <ip:27584>` adds a fallback address to the client READ-ME:

- `OverRosa-demo-client-<date>.zip` for the person who tests: the client, the DLL files and the game data (no settings, no accounts), and `READ-ME.txt` with the steps. The client finds the host by itself on the same network (LAN scan, `client/lan.md`), so the person only clicks Join and the server. Direct IP is the fallback.
- `OverRosa-demo-host-<date>.zip` for the person who hosts: `overrosa_host.exe`, the mods of each profile and one `.bat` for each profile.

The game data comes from the folder that `--game` names. Without it, the script looks for `original/client` and then for the official 0.24b folder of the sister repository.

## The chaos server and its zip

`python -I tools/demo_chaos.py` builds a real game server with four mods (`build/demo/server-chaos`) and starts it. Build the server first with `toolsuild_server.bat`. `--zip` does not start the server. It writes `build/demo/OverRosa-chaos-server.zip` (about 3 MB: the server, its data, the four mods, a `LEIA-ME.txt` in English and Portuguese). Each build makes a new admin password in `config.txt`. A friend extracts the zip and runs `opensubrosa_server.exe`. The server needs a few seconds to start before it answers. `overrosa_pack.exe build/demo/server-chaos/overrosa/mods` checks the four mods (0 bad files).

## The port

The host needs the port 27584 for UDP and for TCP. A friend outside the local network needs one of these:

1. A rule of port forward in the router, for both protocols.
2. A VPN such as Tailscale, ZeroTier or Radmin. The friend then types the VPN address of the host.

## Tests of the demo

The smoke scenarios `consent`, `consentrefuse`, `consentinfo`, `consentsources`, `consentsourcesno`, `consentmany`, `consentbad` and `modmanager` run the same screens against `overrosa_host.exe` on this computer (`client/smoke.md`). `instrumentation/tests/test_host_service.ps1` runs the host and a probe over real sockets.
