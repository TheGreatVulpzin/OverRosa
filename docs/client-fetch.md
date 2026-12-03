# The HTTP client of the client

Files: `src/client/overrosa/fetch.c` and `fetch.h` (the client), `fetch_winsock.c` (the sockets of Windows). The tests are `instrumentation/tests/test_fetch.c` (fake servers) and `host_probe.c` (a real host on the loopback address).

The client asks the host for the offer (`fetch_offer`) and for each file (`fetch_asset`). The server can be hostile, so the client is strict:

- One request on one connection (`Connection: close`). It follows no redirect. A status other than 200 is an error, and the status is in the result.
- The head of the response is at most 8 KB. It must have a plain `Content-Length`: digits only, once, at most 10 digits. A `Transfer-Encoding` or a `Content-Encoding` is refused.
- The client knows the size from the offer. A `Content-Length` that is not that size is refused before it reads the body. The offer has its own limit of 256 KB. The client never reads more bytes than `Content-Length`, and ignores any byte after the body.
- `fetch_asset` computes the SHA-256 of the body and compares it with the hash of the offer. A file that is different in one byte is dropped.
- Time: each wait has an idle limit (10 seconds), and the whole call has a total limit (5 seconds for the offer, 120 seconds for a file). A host that sends one byte at a time cannot keep the call open for ever.
- A wait is cut in slices of 200 ms, and the progress function runs after each slice that had no data. A screen can stay alive and a Cancel works at once, even when the host sends nothing. The wait for a connection is at most 5 seconds.
- The path, the method and the session of the request are checked before anything goes out, so a text with a space or a line break cannot add a header.
- A progress function can stop the call (the Cancel button).

The code uses a `FetchIo` (open, send, receive, close, clock). The tests give it a fake server that is a script of chunks with delays, so a slow host, a host that sends too much, a host that closes in the middle, a wrong size and a bad hash run in a few milliseconds. The game uses `fetch_winsock_io()`. The address is a number: the client makes no name lookup.

The plain HTTP port carries no secret. Each file is checked by its hash. The offer itself is not signed in version 1.
