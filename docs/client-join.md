# The join flow of the client

Files: `src/common/join_flow.c` and `join_flow.h`. It has no screen: the menu (step 4 of M5) reads the state and calls the functions. The tests are `instrumentation/tests/test_join_flow.c` (a fake server and a fake disk) and `join_probe.c` (a real host over the loopback address, run by `test_host_service.ps1`).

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
4. `join_flow_download` with the choice of the player. It asks the cache what is missing, downloads each file by its hash (`fetch_asset`), saves it, and then starts the session layer. On an error the state stays `JOIN_CONSENT` with the text and the file that failed (`failed_mod`, `failed_file`), so the screen can offer Try again. The files that were saved before the error stay in the cache and are not asked again. The progress function can cancel the call.
5. `join_flow_end` frees the offer and ends the session layer (the player leaves the server).

The HTTP address is the address of the join with the port of the ring. The ring cannot send the client to another machine.

## What the real test shows

`test_host_service.ps1` runs `join_probe` against `overrosa_host` for each policy. With `accept` the client ends in `JOIN_READY`, uses the files of the cache (`asset_core_path` gives `overrosa/cache/<hash>`), and the join reaches the game. A second join with the same cache downloads nothing. With `ignore` and `hold` the client ends in `JOIN_NONE`, and the join reaches the game only for `ignore`. With `refuse`, or a client that cannot load maps, it ends in `JOIN_INCOMPATIBLE` with the reason, and sends no join.
