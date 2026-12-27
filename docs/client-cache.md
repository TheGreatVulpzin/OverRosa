# The cache and the session files

Files: `src/client/overrosa/asset_cache.c` (the cache), `cache_disk.c` (the real disk, Windows), `session_files.c` (from an offer to the files that the game uses). The tests are `instrumentation/tests/test_cache.c`, on a fake disk and on the real disk (in a folder of its own under the temporary folder).

## The cache

- The folder is `overrosa/cache/<sha256>`. A file is stored once, however many servers offer it. The name of the file is its hash, so a path from a server never reaches the disk.
- `cache_store` takes the bytes and the hash from the offer, computes the SHA-256 and refuses the file when they differ. The file is written to a temporary file and then renamed, so a reader never sees half a file.
- `cache_verify` reads the file and checks the size and the hash. A file that does not pass is removed. A file that passes gets a new time of last use. The client calls it before each use, because another program can change the folder.
- `cache_trim` keeps the total within the limit (256 MB by default) and removes the files that were used longest ago. The files of the session that is on are never removed, so the total can be above the limit while a session is on. Temporary files left by a crash are removed too. A file whose name is not a hash is left alone and does not count.
- `cache_has_room` asks the disk for its free space (`free_bytes` of the `CacheFs`). A download starts only when the disk keeps 64 MB free after the files that are missing. A disk that cannot say its free space (a test disk) does not stop the download. The join flow checks this before it fetches the first file and shows "There is not enough free space on the disk for the files of this server."

## From an offer to the session

1. The player chooses (`SessionChoice`): which mods to take. The mods that are `required` must be taken.
2. `session_missing` lists the records file of the offer (`SESSION_RECORDS`) and the files of the taken mods that the cache does not have (or has with a wrong hash). A file that two mods share is listed once. The client downloads these files with `fetch_asset` and stores each with `cache_store`.
3. `session_activate` checks every file again, then puts the taken mods in the session layer of the asset core, in the order of the offer, and gives it the hash of the records file (`asset_core_session_records`). After that a game path such as `model/item_ak47.csm` gives the file of the cache. It returns -1 and leaves nothing active when a file is missing or changed, a required mod is not taken, or the asset core refuses a mod (for example, the same id twice).
4. `session_leave` ends the session: every slot goes back to the file of the game (or to the local mods that are always on).
5. `session_trim_cache` runs `cache_trim` with the files of the session protected.
