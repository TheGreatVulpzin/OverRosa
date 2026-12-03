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

## Downloads from external addresses

Files: `src/client/overrosa/url_fetch.c` and `url_fetch.h` (the rules), `url_winhttp.c` (WinHTTP, the HTTPS of Windows). The tests are `instrumentation/tests/test_url_fetch.c` (a fake web, 112 checks) and `url_probe.c` (a real web server, run by hand). The rules are in `protocol.md`, "Downloads from `urls`".

- The code uses a `UrlIo`, so the tests give it a fake web. The `UrlIo` has no way to send a session token, a name or a cookie: the call has only a host and a path.
- An address must be plain HTTPS with a host name from the trusted list (or one that the player allowed). The default list is `github.com`, `release-assets.githubusercontent.com` and `objects.githubusercontent.com`. The match is exact: there is no wildcard. An address with a user name, a port, a fragment, an IP address, `localhost` or a local name is refused before any connection.
- WinHTTP does not follow a redirect and keeps no cookie. The client reads the `Location` header and follows it by itself, at most 3 times, and each hop passes the same rules. A redirect to another host that is not trusted, to `http` or to a relative address ends the download. A 403 or 404 after a redirect (a signed address that expired) makes the client ask the first address again, once.
- One time limit covers all hops. The size, the hash and the limit of the offer decide, as for the files of the server.
- `join_flow` tries the addresses of a file in order. An address that the rules refuse, or that fails, is skipped, and the server itself gives the file last. Only the stop of the player ends the tries. A host that is not trusted is never used without the player. The question about websites asks the player about each host that is not trusted (`consent-screen.md`), and after the answer No the files of that host come from the server.
- The check of the real server: a small file of a GitHub release comes through the redirect of `github.com` to the host of the releases, and a wrong hash and a wrong size are refused.
- Before each request, `url_winhttp.c` resolves the host name with `getaddrinfo`. It refuses the request when any address is not public (private, loopback, link local, shared, multicast, reserved or documentation, also inside an IPv6 mapped, NAT64 or 6to4 address). The rule is `url_ip_public` in `url_fetch.c`. WinHTTP resolves the name again for the connection, so a name could answer differently the second time (DNS rebinding). For that reason, `check_connection` asks the request for the address of the connection (`WINHTTP_OPTION_CONNECTION_INFO`) right after the send, and refuses the answer when that address is not public. The request that went out carries only the path: no cookie, no credentials. The certificate check must still pass for the name. A player behind a private proxy is refused by this check, and the files then come from the host of the game.
- Cancel waits for the end of the call that WinHTTP runs (at most the idle limit of 10 seconds) because the call cannot be cut in slices.
