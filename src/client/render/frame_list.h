/* The frame list of the models to draw. See frame_list.c. */
#ifndef CL_RENDER_FRAME_LIST_H
#define CL_RENDER_FRAME_LIST_H

void __cdecl buildframelist(void);

/* The model of an item type: the one of its record, or the model list for a type of the base with no record. */
int frame_item_model(int type);

/* Say if the item shows in the world: it lies there, or it is in a hand or on such an item. */
int frame_item_shows(int index);

/* Say if the player looks out of the eyes of the human now. The debug key of the free view shows the human from the outside. */
int frame_first_person(int human);

#endif /* CL_RENDER_FRAME_LIST_H */
