/* The simple models of the effects of the game: overrosa:ball, overrosa:ring, overrosa:splat and overrosa:streaks. See effect_models.c. */
#ifndef CL_TEXTURES_EFFECT_MODELS_H
#define CL_TEXTURES_EFFECT_MODELS_H

/* The places of the models in the list "sprite" of the models of the game. The game uses the first two. */
#define SPRITE_MODEL_DEBRIS 1
#define SPRITE_MODEL_BALL 2
#define SPRITE_MODEL_RING 3
#define SPRITE_MODEL_SPLAT 4
#define SPRITE_MODEL_STREAKS 5

/* Make the models. The largest side of each is 1 meter, and the middle is at 0. */
void create_effect_models(void);

#endif /* CL_TEXTURES_EFFECT_MODELS_H */
