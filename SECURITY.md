# Security policy

## Report a problem

Do not open a public Issue for a security problem.

1. Open the *Security* tab of this repository.
2. Choose *Report a vulnerability*.
3. Say what you found, how to repeat it and what it does.

## What counts

- A file from a server (texture, sound, model, map) that crashes the client, writes outside a buffer or reads a file outside the slots.
- A packet or a request that crashes a server that uses the host module, freezes it or writes outside a buffer.
- A way to make the client load or run code from a server, or to download from a domain that the player did not allow.
- A way to skip the consent screen or to make the cache hold a file with a wrong hash.

The rules behind these are in [docs/security.md](docs/security.md) and in the "Trust rules" of [docs/plan.md](docs/plan.md).

## Versions

Only the `main` branch gets fixes.

## Known problems

The first review list is [docs/security.md](docs/security.md). It names open items and the milestone that closes each one.

## Do not post private data

Never post passwords, `config.txt`, recordings or files of the original game.
