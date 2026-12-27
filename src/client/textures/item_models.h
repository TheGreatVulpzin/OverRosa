/* The models of the guns and of the round items. See item_models.c. */
#ifndef CL_TEXTURES_ITEM_MODELS_H
#define CL_TEXTURES_ITEM_MODELS_H

void __cdecl creategunmodel2(int model, int item_type);
void __cdecl createcashmodel(int model, int item_type);

/* The model of the game with the name "overrosa:<name>" (mod_names.h), or -1 for another text. */
int game_model(const char *ref);
/* The item of the game whose model has this name, or -1. */
int game_model_item(const char *ref);

#endif /* CL_TEXTURES_ITEM_MODELS_H */
