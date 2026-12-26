/* The frame list of the models to draw. See frame_list.c. */
#ifndef CL_RENDER_FRAME_LIST_H
#define CL_RENDER_FRAME_LIST_H

void __cdecl buildframelist(void);

/* The model of an item type: the one of its record, or the model list for a type of the base with no record. */
int frame_item_model(int type);

#endif /* CL_RENDER_FRAME_LIST_H */
