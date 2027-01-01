/* The ball that gives a picture of an effect its shadow. See effect_models.c. */
#ifndef CL_TEXTURES_EFFECT_MODELS_H
#define CL_TEXTURES_EFFECT_MODELS_H

/* The places of the models in the list "sprite" of the models of the game. The game uses the first two. */
#define SPRITE_MODEL_DEBRIS 1
#define SPRITE_MODEL_BALL 2

/* Make the ball. Its largest side is 1 meter, and its middle is at 0. */
void create_effect_models(void);

#endif /* CL_TEXTURES_EFFECT_MODELS_H */
