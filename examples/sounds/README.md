# Demo Sounds

Sounds that go on: the engine and the siren of a patrol car, and the noise of a bar.

## Try it

1. Build the mod with `tools/pack_mod.py` (`docs/pack.md`).
2. Copy the result to `overrosa/mods/demo.sounds` of a server or of the client.
3. Write `demo.sounds` in `overrosa/mods/active.txt`.
4. Buy a Patrol Car in the car shop and drive it. The tone of the engine follows its speed.
5. Walk into a bar. The noise starts slowly, and it goes away when you leave.

## The keys

| Key | What it does here |
| --- | --- |
| `loop.engine=motor, siren` | The two sounds play while the engine is on. They take the place of the engine sound of the game. |
| `loop.inside=crowd` | Only a player inside a bar hears the noise. |
| `pitch_by_rpm=100:0.7, 3000:1.2, 8000:2` | The engine sounds higher when it turns faster. |
| `volume_by_rpm=100:0.4, 3000:1` | An engine that turns slowly is not loud. |
| `fade_in=1500ms`, `fade_out=2s` | The noise of the bar starts and stops slowly. |
| `min_distance`, `max_distance` | The sound is at its full volume up to the first distance, and silent after the second one. |

The other states are `loop.always`, `loop.held`, `loop.open`, `loop.locked` and `loop.skid`. `interval=10s..30s` makes a pause between two plays.

The siren goes on with the engine. `examples/lights` has one with a state of its own.

The sounds come from Freesound. `CREDITS.txt` has the authors and the licenses.

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
