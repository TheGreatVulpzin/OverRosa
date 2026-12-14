/* The upload of a texture to OpenGL. See upload.c. */
#ifndef CL_TEXTURES_UPLOAD_H
#define CL_TEXTURES_UPLOAD_H

void __cdecl setuptexture(int texture);

/* 1 when the video card has S3TC and can take compressed levels. It needs an OpenGL context. */
int texture_s3tc_available(void);

#endif /* CL_TEXTURES_UPLOAD_H */
