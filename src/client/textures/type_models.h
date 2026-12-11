/* The models of the object types and of the bullets. See type_models.c. */
#ifndef CL_TEXTURES_TYPE_MODELS_H
#define CL_TEXTURES_TYPE_MODELS_H

void __cdecl createtypemodel(int model, int type_index);
/* Make the model of the object type "type_index" with the rules of the kind "kind": the number of a base type whose cabin, closed
 * back face and windows it takes, or -1 for a plain body. A type of a mod uses the kind of its base. */
void createtypemodel_as(int model, int type_index, int kind);
void __cdecl createbulletmodel(int model, int type, int flat_back);

#endif /* CL_TEXTURES_TYPE_MODELS_H */
