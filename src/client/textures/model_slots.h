/* The model slots of the client: the item models that a mod can replace. See model_slots.c. */
#ifndef CL_TEXTURES_MODEL_SLOTS_H
#define CL_TEXTURES_MODEL_SLOTS_H

/* Build the default model of every slot. */
void models_build_defaults(void);

/* Load again each slot whose file is not the file that its model came from: a mod model replaces
 * the default model, and a slot with no mod file gets its default model back. A file that does not
 * load leaves the model as it was. Then load the models that come from a file only (the model
 * registry). Call it on the main thread (it uploads models). Return the number of models that changed. */
int models_reload_changed(void);

/* The number of slots, and the name and model number of one slot (-1 for a bad index). */
int model_slot_count(void);
const char *model_slot_name(int index);
int model_slot_model(int index);

#endif /* CL_TEXTURES_MODEL_SLOTS_H */
