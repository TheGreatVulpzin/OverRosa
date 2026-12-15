# History of the plan

Notes that were in `docs/modular.md` and went stale. They stay here for the record. The plan and the status are in `docs/modular.md`.

## Done and missing (2026-12-04, updated 2026-12-13)

Done:

- S1: the registry core, and the registries of sounds, textures and models in the client. A new human look uses the texture registry.
- S2: the packets of a sound and of a HUD widget, the host calls, the budget for each client and each second, the welcome of the reference server, the fuzz target `wire`. S2 is done. Two limits stay, both safe (see the S2 section).
- The plan of S2b, S6b, the acceptance demo, the platform and the scripting design. The audit of the item table.
- S3, first step: the item table and the kick list in their own arrays, every content limit in `src/common/content_limits.h`, the client reads all bits of the item type of event 5, and protocol version 2 (negotiated in the ring and the answer) makes the item type 16 bits wide in the shop rows and in event 5.

Missing:

- Written on 2026-12-04, and S1, S2 and S2b are built since. The slices that are not done are in the table of section 4.
- S6, S6b, S7, S8, the acceptance demo, the budgets of each mod, `requires=` in `mod.ini`, the scripting design in code.
- The owner decided the name of the dependency key: `requires=` (2026-12-08). The start values of the budgets are still open.
- `instrumentation/tests/test_server_host.py` was unstable. It read the log before the host started, and the limit of one address left no room for the next call of the probe. Fixed on 2026-12-08 (branch `fix-server-host-test`): eight runs in a row passed.
