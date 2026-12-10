# Holding game: a design for the host

A proposal for the host that uses the host library (SubVulpes-SVS, `overrosa_glue.c`). Nothing in OverRosa depends on it.

## What it is

The holding game keeps a client of the original game in the real game, in round mode, with the protocol of the original game. The client loads the world as usual. It has no body. The only thing that it shows is the text of the chat. The protocol does not change, and no packet is new.

## What stays

- The same port, the same packets, no spectator camera, no new screen.
- The text is chat lines. Only the lines of the chat reach a client of the original game.

## What changes

1. **One reason for each wait.** The host passes a reason to the holding game, and the text follows the reason:
   - `full`: the server has no free player slot. The client waits in a queue.
   - `needs_overrosa`: the server needs the OverRosa client (a map or a mod that is required). Waiting does not help, so there is no queue. The text says where to get the client.
   - `refused`: the policy of the server (`vanilla=refuse`) keeps the client out. The text says so, and the client is let go after the text.
2. **A text that stays on the screen.** A chat line fades after a few seconds. The host repeats the short text (at most 3 lines of 63 characters) on a timer, not every 700 ms. The time of the repeat is a key of `host.ini` (for example `holding_repeat_ms`). Measure how long a line stays on the client of the original game, then set the repeat a little under it. One chat event for each repeat and for each held client costs almost nothing.
3. **A queue, only for `full`, in two layers.** A held client uses a connection (about 60 KB) and a player slot, so the number of held clients has a limit. The queue does not need the same limit.
   - **The window.** At most `holding_window` clients (a key of `host.ini`, for example 32) are held with a connection. Each one sees its position and the reason in the chat, and the text changes when the position changes. Each tick the host checks one thing: is there a free slot and a client at the head of the window? If yes, it takes that client out of the holding game and gives it a body (the normal join). The cost is a loop over the window.
   - **The tickets.** A client behind the window is not accepted. The host keeps its address and the time of its first try (about 16 bytes), in the order of arrival, in a list that holds thousands. The client stays at "Connecting...", and it sends the join again every 100 ms, so the host sees that it still waits. When the window has a free place, the oldest ticket is accepted and enters the window. A ticket whose client does not try for about 3 seconds ends. A client behind the window sees no text and no position. This is the price of no connection.
4. **No kick by time.** The kick at 30 seconds goes. A held client leaves when it closes the game, when it does not answer for a long time (`HOLD_KICK_MS` for silence, not for waiting), or when the host ends its ticket (no try for about 3 seconds).
5. **A slot that does not stay.** A held client uses a player slot now. When a client leaves the holding game, the slot is free in the same tick, so the next one can use it.

## What this does not do

- A client of the original game cannot show a button, a count or a picture. Only chat lines.
- The holding game is not a way to let a client of the original game play a wide world. The server keeps the tables of the original game while it accepts such clients (`sr_wide_allowed`, `docs/modular.md`, section 10), so no client is kept out because of an index.
