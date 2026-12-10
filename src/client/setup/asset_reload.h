/* Load the assets again when the files of a slot change. See asset_reload.c. */
#ifndef CL_SETUP_ASSET_RELOAD_H
#define CL_SETUP_ASSET_RELOAD_H

/* Load again each texture and sound whose file changed. Call it on the main thread (it uploads
 * textures), when no sound plays. Return the number of assets loaded again. */
int asset_reload_changed(void);

/* The sound of the shot of a item type that a mod adds, when its file is loaded, or -1: the shot of the base plays then. */
int item_shot_sound(int type);

#endif /* CL_SETUP_ASSET_RELOAD_H */
