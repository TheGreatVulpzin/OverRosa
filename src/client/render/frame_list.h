/* The frame list of the models to draw. See frame_list.c. */
#ifndef CL_RENDER_FRAME_LIST_H
#define CL_RENDER_FRAME_LIST_H

void __cdecl buildframelist(void);

/* The model of an item type: the model list for the 27 types of the base, the registry for a type that a mod adds. */
int frame_item_model(int type);

#endif /* CL_RENDER_FRAME_LIST_H */
