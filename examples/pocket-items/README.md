# Demo Pocket Items

Two phones, a stack of poker chips and a key for some cars. The items use the models of the game, so the mod has no files of its own.

## Try it

1. Copy the folder to `overrosa/mods/demo.pocket` of a server or of the client.
2. Write `demo.pocket` in `overrosa/mods/active.txt`.
3. Buy the items in the gun store.
4. Hold the Burner Phone in the right hand. The screen shows its number.
5. Use the phone and type 4821 to call the Office Phone. Use the Office Phone to answer.
6. Hold Poker Chips in both hands. Press the key that loads a magazine: one chip goes from the right hand to the left hand.
7. Hold the key for the other hand and press the same key. All the chips go to the right hand.
8. Sell the stack at the bank. Each chip gives 100.
9. Sit in a Town Car or a Metro with the Garage Key. The car starts without its own key.

## The keys

| Key | What it does here |
| --- | --- |
| `phone.number=0` | Each phone gets a number of its own. |
| `phone.number=4821` | This phone always has this number. |
| `dial_effect=none` | The digits of this phone make no sound. `ring_effect` changes the ring in the same way. |
| `money.value=100` | The bank gives 100 for one chip. |
| `money.max_stack_size=20` | One item holds up to 20 chips. |
| `key.unlocks=#garage` | The key works for each car with this tag. |

F1 shows the keys for the money and for a key with its container.

`key.unlocks` can also name a container: see the Safe Key in `examples/containers`.

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
