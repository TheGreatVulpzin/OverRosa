/* The phone, the key and the money of an item: the parts "phone.", "key." and "money." of its record (mod_parts.h, docs/mod-keys.md).
 *
 * The code asks here if an item has the part, and never for the type of the thing of the game. The cell phone and the key of the game have the
 * parts too. The bills of the game (cash_2) are not here: one item holds up to 10 bills with a different value each. */
#ifndef SR_ITEM_PARTS_H
#define SR_ITEM_PARTS_H

/* Read the parts of the records. The items and the vehicles call it, because a key names both. */
void item_parts_reload(void);
/* A new item gets its number and its first piece of money. */
void item_parts_created(int item);

int item_is_phone(int type);
/* The number that an idle phone shows, or 0 for a phone of the game. */
int item_phone_shown(int item);
/* Say if no phone and no team has the number. */
int item_phone_is_free(int number);

/* Say if the key opens the one vehicle that it came with (Item.vehicle_id). */
int item_key_owns(int type);
/* A player that drives with a key for this type of vehicle can start it. This runs after the keys that belong to one vehicle. */
void item_keys_tick(void);
/* Say if a key of a type opens a container of a type. The help of the client asks it too. */
int item_key_fits(int key, int container);
/* Say if a key of a type opens an object: a vehicle or a prop. */
int item_key_opens(int key, int object);
/* The use key on a key in a hand: it locks or unlocks the container in the other hand. Return 0 when nothing changed. */
int item_key_use(int item);

int item_is_money(int type);
/* How many pieces one item can hold, and how many it holds. */
int item_money_most(int type);
int item_money_count(int item);
/* What the whole item is worth. */
int item_money_value(int item);
/* The load key with money in the hand "hand". The first hand (0) gives one piece to the other hand, which can be empty. The second hand (1) gives
 * all that fits. Return 0 when no piece moved. */
int item_money_move(int human, int hand);

#endif /* SR_ITEM_PARTS_H */
