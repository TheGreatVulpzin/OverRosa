/* The models of the vehicle types of the mods (slice S4 of docs/modular.md). */
#ifndef CL_TEXTURES_VEHICLE_MODELS_H
#define CL_TEXTURES_VEHICLE_MODELS_H

/* The model of an object type: the model of the base table for a base type, a model of the slots above the registries for a
 * vehicle type of a mod. A type that has none gives model 0, which draws nothing. */
int vehicle_model_of(int type);

/* Make the model of each vehicle type that the last reload of the records added or changed, from the particles of its object type. */
void vehicle_models_build(void);

#endif /* CL_TEXTURES_VEHICLE_MODELS_H */
