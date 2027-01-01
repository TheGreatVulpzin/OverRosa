# Demo Attachments

A scope and a silencer for the M-16 of the game, and a rifle that comes with its scope. `make_files.py` makes the two models and the two pictures. `CREDITS.txt` names the authors of the sounds.

## Try it

1. Copy the folder to `overrosa/mods/demo.attachments` of a server or of the client. Build it first with `tools/pack_mod.py` (`docs/pack.md`), because the models are `.obj` files.
2. Write `demo.attachments` in `overrosa/mods/active.txt`.
3. Buy an M-16, the scope and the silencer in the gun store.
4. Hold the gun in the right hand and the scope in the left hand. Press the key that loads a magazine.
5. Raise the gun. The picture of the scope covers the screen, and the zoom is 6x.

With an empty left hand the same key takes the magazine out first, and then the piece that went on last. The scope of the Scout Rifle stays on.

## The keys

| Key | What it does here |
| --- | --- |
| `mount.sight=0, 0.038, -0.06` | A place on the gun: right, up and back from its center. |
| `mount.sight.item=scope` | A new gun has this item there. |
| `mount.sight.locked=true` | The item cannot come off. |
| `fits_in`, `fits_mount` | The guns that take the piece, and the name of the mount. |
| `attachment.gun.zoom=6` | Changes a key of the gun while the piece is on it. |
| `attachment.gun.recoil*=0.7` | Multiplies the value of the gun. `+=` and `-=` work too. |
| `attachment.point.muzzle` | Moves the muzzle to the end of the silencer. |
| `attachment.fire_effect` | The shot looks and sounds like this effect. |
| `gun.zoom_overlay` | The picture over the screen while the player aims. Its middle must be transparent. |
| `gun.view_recoil=2` | Each shot turns the view of the shooter up by 2 degrees. |

The M-16 is a thing of the game, so `type=patch` with `patch=overrosa:m16` adds the mounts. Another mod can add a piece with `fits_in` and no patch.

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
