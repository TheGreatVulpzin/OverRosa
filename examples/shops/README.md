# Demo Shops

A store in a building of the game, and a kiosk that a player can put on the street. `make_files.py` makes the models and the picture. `CREDITS.txt` names the authors of the sounds.

## Try it

1. Build the mod with `tools/pack_mod.py` (`docs/pack.md`), because the models are `.obj` files.
2. Copy the result to `overrosa/mods/demo.shops` of a server or of the client.
3. Write `demo.shops` in `overrosa/mods/active.txt`.
4. Go in a convenience store and open the menu of the shop (`Tab`).
5. Buy a Kiosk Kit in the gun store and use it on the street. The kiosk stands in front of you, and it has a shop too.

## The keys

| Key | What it does here |
| --- | --- |
| `location=overrosa:conveniencestore1` | Each convenience store of the map has the shop. `overrosa:conveniencestore1@149,273` is only one of them. |
| `location=kiosk` | Each kiosk has the shop. |
| `tab.food=soda, sandwich` | A tab with two rows. Its title is `Food`. |
| `tab.first_aid=overrosa:bandage, checkup` | A row can be an action. The checkup heals the player, and it costs money only when it heals. |
| `tab.goods` | Twelve rows, so the tab has two pages. The car comes with its key. |
| `sell_list` | What the player can sell here. The shop pays half of the price. |
| `price.newspaper=1` | The price of one thing in this shop. |
| `price_scale=2` | The kiosk is twice as expensive. |
| `stock.sandwich=5`, `restock_time=10min` | Five sandwiches for all players, and five again after ten minutes. |
| `buy_limit=3`, `buy_limit_time=1min` | One player buys three things in a minute. |
| `buy_effect=register` | The sound of a purchase. |
| `shop=snack_stand` | The short form: the soda goes in the list of this shop. |

All keys are in [mod-keys-built.md](../../docs/mod-keys-built.md).
