/* Load the new assets of the registries again when the active mods change. See registry_reload.c. */
#ifndef CL_SETUP_REGISTRY_RELOAD_H
#define CL_SETUP_REGISTRY_RELOAD_H

/* Load a file into a number of a table. Return 1 when the file passes the rules of its loader. */
typedef int (*RegistryLoad)(int number, const char *file);
/* Make a number of a table empty again. */
typedef void (*RegistryClear)(int number);

/* Go through the free range of a kind (AssetKind). A number whose file changed loads the new file. A number
 * that has no file now, or whose new file fails, becomes empty. Return the number of entries that changed. */
int registry_reload_changed(int kind, RegistryLoad load, RegistryClear clear);

/* Run the shared rules of media_check on a file of a server before a decoder reads it: media_check_sound for a sound,
 * media_check_png for a picture. A kind with no rule here passes. Return 1 when the file passes. A DDS file is
 * checked by its own loader, so call this for a picture only after the DDS loader refused it. */
int registry_file_passes(int kind, const char *path);

/* Say if a number of a kind holds a file of a mod now. */
int registry_number_loaded(int kind, int number);

#endif /* CL_SETUP_REGISTRY_RELOAD_H */
