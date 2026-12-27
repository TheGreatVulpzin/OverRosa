/* The list of what is in the container of the right hand. The mouse wheel chooses an item, and the reload key takes it to the left hand.
 *
 * The client knows the contents from the item events. It sends the choice as the item action of the game that a bill and a phone use, and the
 * server checks it (human_take_stored). */
#ifndef SR_CLIENT_CONTAINER_LIST_H
#define SR_CLIENT_CONTAINER_LIST_H

/* The open chest that a player on foot looks at, or else the container in the right hand, when it is open and things are in it. Else -1. */
int container_list_shown(int player);
/* Take the wheel and the reload key. Return 0 when no list shows, so the wheel still changes the speed of the walk. */
int container_list_input(int player);
void container_list_draw(int player);

#endif /* SR_CLIENT_CONTAINER_LIST_H */
