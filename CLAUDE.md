# CLAUDE.md

OverRosa: the Sub Rosa client that loads assets from the server. Plan: `docs/plan.md`. API draft: `docs/protocol.md`.

**Language:** everything in the repo is English (code, comments, docs, commit messages). Chat with the owner in Portuguese (BR).

**Comments and docs:** ASD-STE100 style. Short sentences, active voice, simple words. No emojis. No dashes as punctuation. Comments say why, and describe the code only, never the process.

## Rules

- A server never sends code or an arbitrary file. Only data for slots of the fixed table, with limits.
- A server without OverRosa support must keep working. No change in the vanilla UDP packets.
- A file from a server is not trusted. Every parser checks each count and size against its buffer.
- Never version the original executables or game data. Never copy `config.txt` or recordings into docs or commits.
- Commit author: Vulpzin. No tool or AI attribution in commit messages.
- Work on a branch, open a pull request, wait for green CI, merge with a merge commit. Ask the owner before each push, tag, release and pull request. The owner writes the tag text.
- Run commands over 1 minute in the background.
- Delete a folder or branch only after you list it and check it.
- The base is OpenSubRosa24 (remote `upstream`). Take fixes from it by cherry-pick or merge.
