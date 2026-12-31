# libogg and libvorbis

These two libraries of Xiph.Org read the OGG files of the mods. `src/client/audio/ogg_decode.c` is the only code that calls them.

| Library | Source | Commit | SHA-256 of the archive |
| --- | --- | --- | --- |
| libogg | <https://github.com/xiph/ogg> | `06a5e0262cdc28aa4ae6797627a783b5010440f0` (2026-03-02) | `fd7ab06f9fe9ace6b75d4223cf9034c9648cbe9f16120a344ec82f27c605ca11` |
| libvorbis | <https://github.com/xiph/vorbis> | `1b75110b5a2754ba1931d82dd83cb822b266a21d` (2026-08-04) | `bd0f08c8a63debdce27dd71de7d953f9c92e410d1cfe263220bcb49fff2ab749` |

- License: BSD with 3 clauses. The text is in `COPYING`.
- The commits are newer than the last releases (libogg 1.3.6, libvorbis 1.3.7), because the corrections of 2026 are in no release.
- Not here: `vorbisfile`, which has two open faults (CVE-2026-137078 and CVE-2026-137079), and `vorbisenc`, because the game writes no OGG file.
- The files for writing (`analysis.c`, `psy.c` and others) are here only because the other files name their functions.

Do not change a file. `ORIGINAL.sha256` has the hash of each one, and `tools/ci/check_repo.py` compares them. Only `include/ogg/os_types.h` is of
OverRosa: it gives the libraries memory with a limit.

For a new version, copy the same files from the new commit, make `ORIGINAL.sha256` again, and write the commits here. Then run the fuzz target `ogg`.
