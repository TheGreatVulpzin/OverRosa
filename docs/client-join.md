# The join flow of the client

Files: `src/client/overrosa/join_flow.c` and `join_flow.h`. It has no screen: the menu (step 4 of M5) reads the state and calls the functions. The tests are `instrumentation/tests/test_join_flow.c` (a fake server and a fake disk) and `join_probe.c` (a real host over the loopback address, run by `test_host_service.ps1`).

The game keeps its own join: the packet that repeats each 100 ms until the reply (type 6) comes. The flow decides what the client does with a ring and when the game may send that join.

## States

| State | Meaning | May the game send its join? |
| --- | --- | --- |
| `JOIN_OFF` | The option `overrosa=0` is set. Every ring is ignored. | Yes |
| `JOIN_WAITING` | No ring yet. | Yes (the host rings after a join) |
| `JOIN_ANSWERED` | The ring came and the answer went out. | No |
| `JOIN_CONSENT` | The offer is in. The player chooses. | No |
| `JOIN_NONE` | The server has no file for this client. | Yes |
| `JOIN_INCOMPATIBLE` | The server and the client do not fit. `error` has the reason of the server. | No |
| `JOIN_READY` | Every file is in the cache and the session layer is on. | Yes |
| `JOIN_VANILLA` | A reply came with no ring: a server without OverRosa. | Yes |
| `JOIN_FAILED` | The offer could not be read. `error` has the text. | No |

A server without OverRosa never rings, so the client adds no wait there: the game gets its reply as before, and `join_flow_game_reply` sets `JOIN_VANILLA`.

## The calls

1. `join_flow_start` (the address of the server as a number, and whether OverRosa is on).
2. `join_flow_packet` for each UDP packet. The caller says whether it came from the address and port of the server, because the flow does not see the sender. A ring from another sender is used up and ignored. A ring from the server makes the answer (the API version, the client version, whether the client can load maps, the number and the session of the ring). The host rings again while it waits, and the flow sends the same answer again, so a lost answer does not stop the join. A second ring with another number is ignored.
3. `join_flow_get_offer` asks `POST /overrosa/v1/offer` with the limits of the client. When the host answers 403 (it does not know the session, so the answer was lost), the flow sends the answer again, waits 150 ms and asks again, up to 5 tries.
3b. `join_flow_sources` lists the hosts of the addresses of the missing files that the client does not trust. `join_flow_allow_host` adds a host (a host of the file `trusted.txt`, read by `trusted_hosts.c`, or one that the player allowed in the question about websites). The flow keeps at most 72 allowed hosts.
4. `join_flow_download` with the choice of the player. It asks the cache what is missing, downloads each file by its hash (`fetch_asset`), saves it, and then starts the session layer. On an error the state stays `JOIN_CONSENT` with the text and the file that failed (`failed_mod`, `failed_file`), so the screen can offer Try again. The files that were saved before the error stay in the cache and are not asked again. The progress function can cancel the call.
5. `join_flow_end` frees the offer and ends the session layer (the player leaves the server).

The HTTP address is the address of the join with the port of the ring. The ring cannot send the client to another machine.

## What the real test shows

`test_host_service.ps1` runs `join_probe` against `overrosa_host` for each policy. With `accept` the client ends in `JOIN_READY`, uses the files of the cache (`asset_core_path` gives `overrosa/cache/<hash>`), and the join reaches the game. A second join with the same cache downloads nothing. With `ignore` and `hold` the client ends in `JOIN_NONE`, and the join reaches the game only for `ignore`. With `refuse`, or a client that cannot load maps, it ends in `JOIN_INCOMPATIBLE` with the reason, and sends no join.

## The thread of the network

The calls that wait run in a thread (`src/client/overrosa/join_task.c`), so the screen never waits for the server. The thread of the game starts a task (`JOIN_TASK_OFFER` or `JOIN_TASK_DOWNLOAD`), reads `join_task_progress` each frame, can call `join_task_cancel`, and calls `join_task_wait` when `join_task_running` says that the thread ended.

- While a task runs, only the task touches the flow. The game reads the flow again after `join_task_wait`.
- The download has two halves. `join_flow_download_files` gets the files into the cache (it runs in the thread). `join_flow_activate` starts the session layer of the asset core. It changes what the game reads, so the thread of the game calls it after the wait. `join_flow_download` does both in one call, for the tests.
- The answer that the flow wants to send again (a lost answer) goes to a queue. `join_task_pump` sends it from the thread of the game, because the answer must leave from the same socket as the join, and the buffers of the game are not for two threads.
- Cancel stops the wait after the next slice (about 200 ms). The offer then ends in `JOIN_FAILED` with the text `Canceled.`, and a download ends in `JOIN_CONSENT` with the same text, so the player can choose again.

## The message and the image of the server

The offer can carry a message of the day (`motd`) and the hash of an image (`icon`). `join_flow_get_offer` also gets the image into the cache, so the consent screen can show it. A server that cannot give the image does not stop the join: the screen shows no image. `join_flow_icon_path` gives the path of the image in the cache when it passed the check.

## The screens

`src/client/menu/overrosa_join.c` shows the screens of `consent-screen.md` inside the connect screen (`connectmenu` in `front.c`). The connect screen gives each ring and answer to the join flow, does not send the join while an OverRosa screen is on, and ignores a reply of the game until the files are in use (a reply that comes early is sent again by the host when the client joins). The phases are: the thread asks for the offer (`Connecting...`), the consent screen, the download with a progress bar, `Try again` or `Cancel` after a failed file, and the messages for an incompatible server and a failed request.

- A remembered offer (`offer_memory.c`) skips the consent screen and starts the download at once.
- The phase `OR_PHASE_SOURCES` is the question about websites (`consent-screen.md`). It shows between `Join` of the consent screen and the download, only when `join_flow_sources` finds a host.
- Cancel during the download joins the server with the default files when no mod is `required`, and returns to the menu when one is.
- When the files are in use the client loads them (`asset_reload_changed`, `world_reload_changed`). A map that does not fit the lists that the client made stops the join with a message and puts the default files back.
- When the player leaves the server (or cancels), `overrosa_join_end` ends the session layer and loads the files of the game again.
- The image of the server is read from the cache, checked as a PNG of at most 256 by 256 pixels, and drawn from the last slot of the texture table.
- `overrosa=0` in `config.txt` turns the whole thing off. Every ring is ignored then.
