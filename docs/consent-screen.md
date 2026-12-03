# The consent screen and the screens around it

Approved by the owner on 2026-12-03. The texts are in English, as the rest of the game. The screens use the menu look of the game. This is the text and the rules. The code comes with M5.

## The consent screen

The client shows it when the server offers at least one mod.

```
[server image 128x128]   <server name>
                         <message of the day, up to 256 characters>

MODS                                    SIZE
[x] Sharp AK  1.0                       40 KB    Optional
[x] Desert Textures  2.1                1.2 MB   Optional
[x] Small City  0.3                     4 KB     Required: changes the map
Total download: 1.2 MB

SERVER PLUGINS (information only)
Bans 0.1.0

YOUR MODS [i]
Red Hands 1.0

[Join]   [Join without optional mods]   [Cancel]
[ ] Remember my choice
```

The screen has no text that explains it (the games with a server screen, like Unturned and Garry's Mod, have none). The only help is the `[i]` next to `CLIENT MODS`.

Rules:

1. A mod that is `required` shows its box checked and dimmed, and the player cannot change it. `Join without optional mods` turns off every optional mod. Cancel returns to the menu.
2. `PLUGINS` is a table with the name and the version of each plugin that the server sent. The owner of the server decides to send the list (it is on by default, and the host module has the switch `hide_plugins`). The client has no switch for it, and it never downloads or runs a plugin. With no plugin the table is not shown.
3. `CLIENT MODS` is a panel at the right of the table of mods. It lists the client mods that are on. The client always sends this list to the server (the id, the version and the hash of the file list of each mod), so the screen shows it. The `[i]` at the right end of the head of the panel shows this text: `The server can see this list.` The title `CLIENT MODS` opens the Mod Manager (`mod-manager.md`).
4. `Remember my choice` keeps one value: the hash of the whole list of files that the player accepted, with the choices of the optional mods. The next join to a server whose offer has the same hash skips this screen. A changed offer shows the screen again. The client does not keep the address of the server, and a server cannot read this value.
5. The server name comes from the server list or from the address that the player typed. The message and the image come from the offer (see below). The client cuts the name to 64 characters and the message to 256, shows plain text only (no control characters), and decodes the image with the same hardened PNG reader as the textures.

## The tabs

Below the image and the message there are two tabs: `Server Mods` and `Server Info`. They show only when both have content.

- `Server Mods` is the screen above: the table of mods, the table of plugins and the panel `CLIENT MODS`. The title `CLIENT MODS` is the button of the Mod Manager.
- `Server Info` has the table `DETAILS` (the game mode, the players and the ping from the server list, then the lines that the server sent) and the panel `PLAYERS` with the names. A table with no rows is not shown, and the other tables take its place.
- A server that has no mods and says something about itself (a message, an image, plugins, lines or players) gets only the info screen, with `Cancel` and `Join`. The plugins are in its table `PLUGINS`. If the player has client mods, the button `Mod Manager` is in the middle of the bottom row. A server that says nothing joins at once, and so does a server that does not use OverRosa.

## The question about websites

Some files of an offer have addresses (`urls`) on websites that are not in the default list of the client and that the player did not trust before. When the player presses `Join` on the consent screen, the client looks at the files that it still needs (the files in the cache need no download) and lists the hosts of their addresses that it does not trust. If there is at least one, the questions show first: one question for each host, one after the other. A question is a short text and three buttons, with no table:

```
This server wants to download files from
example.com
Do you accept it?
[ Yes ]  [ Yes and remember my choice ]  [ No ]
```

- `Yes` allows the host of the question for this join.
- `Yes and remember my choice` does the same and keeps the host in `overrosa/trusted.txt` (one name for each line, at most 64). The next join does not ask about it. A line of the file that is not a plain host name is dropped when the file is read.
- `No` allows nothing for this host. The client gets its files from the server itself. Escape is `No`.
- The download starts after the answer to the last question.
- The server can name at most 8 hosts: a host past that is not asked, so the client does not use it.
- A remembered offer skips the consent screen and this question too. It uses the default list and the trusted list, and gets the other files from the server.
- The question shows only for files that the client must download. A client that has the files in its cache is not asked.

The same rules of `protocol.md` hold for every host: HTTPS only, an exact host name (no wildcard, no address of a machine), at most 3 redirects and each redirect passes the same rules, and the hash decides. A host that the player allowed is a host for this join only, unless `Yes and remember my choice` was the answer.

## The offer fields for this screen

The offer gets optional fields (`protocol.md`). A client that does not know them skips them.

| Field | Meaning |
| --- | --- |
| `motd` | The message of the day. UTF-8 text, at most 256 characters. |
| `icon` | The image of the server: an object with `sha256` and `size` (no path), a PNG of at most 256 KB and 256 by 256 pixels. The client gets it by its hash, like a file, and shows it scaled to 128 by 128. |
| `details` | At most 8 lines of information: objects with `name` (at most 24 bytes) and `value` (at most 48 bytes), for example the map or the rules. |
| `players` | At most 32 names of the players that are in the game (at most 32 bytes each). |

## The screens around it

- **Download:** `Downloading... 3 of 5 files (1.2 MB of 4.0 MB)` and a `[Cancel]` button. Cancel joins with the default files if no mod is `required`, and returns to the menu if one is.
- **Incompatible server:** the screen of a game that cannot connect. The title is `Failed to connect`, the description is `Your client is incompatible with this server.`, and under it, in a smaller and dimmer text, the simple reason of the server when it gave one (at most 128 characters), for example `Version is below 1.2.5`. The client shows the reason as it is. The text is in the middle of the screen, and the button `[Back]` is under it. Other failures of the join use the same screen: the title `Failed to connect` and the description of the error.
- **A file fails the hash check:** `A file from this server failed the hash check. Please try again.` The client drops the file, shows the name of the file, and offers `[Try again]` and `[Cancel]`.

## What the hash check is

The offer gives the SHA-256 of each file (a code of 64 characters, like a fingerprint). After the download the client computes the same code from the file it got and compares the two. A file that is different in one byte is dropped. The check catches a damaged download, a file that was swapped on the way, and a mirror that served another file. Before the hash the client also checks the size, the path and the type of the content. The hash does not say that a file is good, only that it is the file that the server announced.

## The look of the screen

The screen follows the form of the server screen of Unturned: dark panels with a head band, the name of the server in a panel on top, the image and the message together in the next panel, the tables, and one row of four buttons of the same width at the bottom (`Cancel`, `Remember my choice`, `Join without optional mods`, `Join`). The mods are a table with a column for the name, the version and the size. One small button for each row turns the mod on or off. A mod that is required has a button that cannot be changed (it is dimmed, and the text of the row is not). There is no other mark. The name of the server and the image with the message are as wide as the table of mods and the panel of the client mods together. The table of mods and the table of plugins have the same width (the left column). The panel of the client mods is in the right column, as tall as the table of mods and the table of plugins together, or as tall as the table of mods when the server sent no plugin. The space of the right column above it is kept for more information about the server. A table is as tall as its rows (at least 2 and at most 6 for the mods). A list of more than 6 mods has a scroll bar at the right edge of the rows, as tall as the rows: an arrow at each end (one row for each click, and again while the button is down), a track, and a thumb that is as tall as the share of the list in view. A click on the track takes the thumb to the mouse, and the thumb follows the mouse while the button is down. The wheel scrolls one row for each step. The positions are fractions of the menu screen of the game (1024 by 640), which the game stretches to the size of the window, so the screen fits any resolution.
