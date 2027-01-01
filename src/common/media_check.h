/* The rules for the files of a mod that the client loads: models (.csm), sounds (.wav and .ogg) and pictures (.png and .dds).
 * The client uses the rules for models and sounds when it loads a file, and the host and the pack tool use the same
 * code on the bytes of a file, so a file that the host offers is a file that the client accepts. The code works on
 * memory only and needs no game file. Each check returns NULL when the file is good, or a short text that
 * says what is wrong. */
#ifndef SR_MEDIA_CHECK_H
#define SR_MEDIA_CHECK_H

#include <stddef.h>

#include "content_limits.h"
#include <stdint.h>

/* Pictures: the shared image of the client holds 4096 by 4096 points. */
#define MEDIA_PNG_MAX_SIDE 4096u

/* Compressed pictures (.dds): the header of 128 bytes and the blocks of S3TC. Only DXT1 (opaque or one bit of alpha) and DXT5 (full alpha),
 * no cube map, no volume, no extra header. The side of the picture is a power of two, from 1 to MEDIA_PNG_MAX_SIDE, as the game demands for a material. A picture can have a chain
 * of levels, each half the one before it (at least 1), down to the level of 1 by 1 or fewer. */
#define MEDIA_DDS_HEADER_SIZE 128u
#define MEDIA_DDS_MAX_LEVELS 13u
/* The largest good file: 4096 by 4096 in DXT5 with all 13 levels. */
#define MEDIA_DDS_MAX_FILE (23u * 1024u * 1024u)
#define MEDIA_DDS_DXT1 1
#define MEDIA_DDS_DXT5 5

/* What a good DDS file holds. The pointers go into the bytes that were checked. */
typedef struct DdsView {
    uint32_t width, height;
    unsigned levels;
    int format; /* MEDIA_DDS_DXT1 or MEDIA_DDS_DXT5 */
    const uint8_t *level[MEDIA_DDS_MAX_LEVELS];
    size_t level_size[MEDIA_DDS_MAX_LEVELS];
} DdsView;

/* The size in bytes of one level: 4 by 4 blocks of 8 bytes (DXT1) or 16 bytes (DXT5). */
size_t media_dds_level_size(uint32_t width, uint32_t height, int format);

/* Check a whole DDS file: the signature, the header sizes and flags, the format, the sides, the number of levels, and that the bytes after
 * the header are exactly the blocks of all the levels. Fill "view" when it is not NULL. */
const char *media_check_dds(const uint8_t *file, size_t size, DdsView *view);

/* Sounds: one or two channels, from 4000 to 96000 Hz, up to one hour. A WAV file has 8 or 16 bit integer samples, and an OGG file has Vorbis. */
#define MEDIA_SOUND_MIN_RATE 4000
#define MEDIA_SOUND_MAX_RATE 96000
#define MEDIA_SOUND_MAX_CHANNELS 2
#define MEDIA_SOUND_MAX_SECONDS 3600

/* Models: the model in work has room for 8192 vertices and 8192 triangles (content_limits.h). */
#define MEDIA_CSM_MAX_VERTS ((unsigned)CONTENT_MODEL_MAX_VERTS)
#define MEDIA_CSM_MAX_TRIS ((unsigned)CONTENT_MODEL_MAX_TRIS)
#define MEDIA_CSM1_HEADER_SIZE 20u
#define MEDIA_CSM2_HEADER_SIZE 8u
#define MEDIA_CSM_VEC_SIZE 12u
/* The largest file of version 2. */
#define MEDIA_CSM2_MAX_FILE (1024u * 1024u)
/* The shading numbers of version 2. */
#define MEDIA_CSM2_FLAT (-2)
#define MEDIA_CSM2_SMOOTH (-1)

/* Skin and clips of a model of version 2 (slice S5c). The chunks SKEL, SKIN and CLIP are all little endian:
 *   SKEL  u32 count (1 to 128), then for each joint 36 bytes: i32 parent (-1 for a root, else a lower joint number), u32 bone
 *         (0 to 14, the bone of the human of the game, or 0xffffffff for none; a bone at most once), f32 position[3] and a unit
 *         quaternion f32 rotation[4] (x, y, z, w) of the rest pose, in the space of the parent. The vertices of the model are in the
 *         rest pose.
 *   SKIN  for each vertex of the model 8 bytes: u8 joint[4] and u8 weight[4]. The 4 weights sum to 255. A joint with weight 0
 *         has any joint number that exists.
 *   CLIP  u32 count (1 to 16), then for each clip: char name[16] (a to z, 0 to 9 and "_", padded with zero bytes, a name once),
 *         f32 length in seconds (0.05 to 60), u32 track count (up to the joint count), then for each track: u32 joint (a joint once in a clip),
 *         u32 rotation keys (0 to 256), u32 position keys (0 to 256), the rotation keys (f32 time, f32 quaternion[4]) and the
 *         position keys (f32 time, f32 position[3]). The times of a track rise and stay from 0 to the length.
 * SKIN and CLIP need SKEL. A file with a bad number in these chunks is refused whole.
 *
 * HIDE (optional, for a body that sits under clothes): u32 count (1 to 255), then "count" masks (u32, bit n is the part n of the body, never 0),
 * then for each triangle one byte: 0 means the triangle is always drawn, and a number n means that the parts of the mask n (from 1) cover it. The
 * client does not draw it while one of these parts shows, and draws it when all of them are off. So a dress and a jacket can cover the same
 * skin. The triangle stays in the file, so a body can show its arms again when the sleeves are taken off. A client
 * that does not know the chunk skips it and draws the whole body. */
#define MEDIA_HIDE_MAX_MASKS 255u
/* 256 is the most that the SKIN chunk can hold: the joint number of a vertex is one byte. */
#define MEDIA_SKIN_MAX_JOINTS 256u
/* The largest place of a vertex, a joint or a position key of a skinned model, in the units of the model (the human of the game is about 2 high). */
#define MEDIA_SKIN_MAX_COORD 1024.0f
/* The largest distance between two vertices of a skinned model along one axis. A human of the game is about 1.8 high, so a body cannot be a
 * giant or cover the view of the player. Slice S5c, the rule of the size of a model. */
#define MEDIA_SKIN_MAX_EXTENT 8.0f
#define MEDIA_SKIN_BONES 15u
#define MEDIA_SKIN_NO_BONE 0xffffffffu
#define MEDIA_SKIN_JOINT_SIZE 36u
#define MEDIA_SKIN_VERTEX_SIZE 8u
#define MEDIA_CLIP_MAX_CLIPS 16u
#define MEDIA_CLIP_MAX_KEYS 256u
#define MEDIA_CLIP_NAME_SIZE 16u
#define MEDIA_CLIP_MIN_SECONDS 0.05f
#define MEDIA_CLIP_MAX_SECONDS 60.0f

/* What a good model file holds. The pointers go into the bytes that were checked, and they are valid while those
 * bytes are. Version 1 has "vert", "normal", "tangent" (verts * 12 bytes each) and "tri" (tris * 12 bytes). Version 2
 * has "vert" and "tri" always, and the other chunks when the "have" flag is set. */
typedef struct CsmView {
    int version;
    uint32_t verts, tris;
    const uint8_t *vert, *normal, *tangent, *tri;
    const uint8_t *texc, *shad;
    size_t vert_size, tri_size, texc_size, shad_size, normal_size;
    int have_texc, have_shad, have_normal;
    /* Version 2: 1 when one shading number is not flat. */
    int smooth;
    /* Version 2 with a skeleton: the chunks (checked) and the joints. "bone_mask" has bit n set when a joint maps to bone n of the
     * human of the game, so the 15 bones are all there when it is 0x7fff. */
    const uint8_t *skel, *skin, *clip;
    size_t skel_size, skin_size, clip_size;
    uint32_t joints, clips, bone_mask;
    int have_skel, have_skin, have_clip;
    /* The chunk HIDE (checked): one byte for each triangle, or NULL. */
    const uint8_t *hide_masks; /* hide_count masks of 4 bytes */
    uint32_t hide_count;
    const uint8_t *hide; /* a byte for each triangle */
    int have_hide;
    /* The chunk HITS (checked): MEDIA_HITS_SIZE bytes, 15 little endian floats, or NULL. */
    const uint8_t *hits;
    int have_hits;
    /* The chunk SPRG (checked), or NULL. */
    const uint8_t *spring;
    size_t spring_size;
    uint32_t springs;
    int have_spring;
    /* The chunk SPLM (checked), or NULL: one f32 for each chain, after a u32 count. */
    const uint8_t *spring_limit;
    int have_spring_limit;
} CsmView;

/* SPRG (slice S5c, optional, needs SKEL): spring bones, the secondary motion of hair, a skirt or a tail. The client runs them, no server does.
 *   u32 chain count (1 to MEDIA_SPRG_MAX_CHAINS, 64), then for each chain: u32 joint count (2 to MEDIA_SPRG_MAX_JOINTS), f32 stiffness (0 to 4),
 *   f32 drag (0 to 1), f32 gravity (0 to 20, in units per second squared, along the world -y), u32 collider mask, then u32 joint[count].
 * After the last chain: u32 collider count (0 to MEDIA_SPRG_MAX_COLLIDERS), then for each collider (20 bytes): u32 joint, f32 offset[3] (the place of the
 * center from the joint at rest, in the axes of the model, each from -4 to 4), f32 radius (0.005 to 1). Bit k of the mask of a chain says that the chain
 * hits collider k, so the mask may use only the bits below the count. A collider is a sphere that follows its joint. A capsule is some spheres.
 * The first joint of a chain is the pivot: the body moves it, and the chain does not. Each next joint has the one before it as its parent and
 * has no bone of the game (0xffffffff). A joint that moves is in one chain only, and it is never the pivot of a chain. The pivot may be the
 * pivot of other chains. A file with a bad number is refused whole. */
/* SPLM (slice S5c, optional, needs SPRG): the largest turn of each chain from its rest shape, as VRChat PhysBones calls it "Max Angle" of the limit type "Angle".
 *   u32 chain count (the same as in SPRG), then f32 degrees[count]. A value of 0 means the default of the client (70 degrees). Any other value is from
 *   MEDIA_SPLM_MIN_DEGREES to MEDIA_SPLM_MAX_DEGREES. The chunk is only a limit of the look, so a reader that does not know it skips it. */
#define MEDIA_SPLM_MIN_DEGREES 5.0f
#define MEDIA_SPLM_MAX_DEGREES 120.0f
#define MEDIA_SPRG_MAX_CHAINS 64u
#define MEDIA_SPRG_MAX_JOINTS 16u
#define MEDIA_SPRG_MAX_COLLIDERS 32u

/* The chunk HITS (slice S5d): the hit radius of each of the 15 bones of the game, 15 little endian floats of 4 bytes, each from
 * MEDIA_HITS_MIN to MEDIA_HITS_MAX. The pack tool writes it from the skin weights. The body record can choose it with hit_mode=model. */
#define MEDIA_HITS_SIZE 60u
#define MEDIA_HITS_MIN 0.05f
#define MEDIA_HITS_MAX 0.75f

/* Check a whole model file, version 1 or 2. Fill "view" when it is not NULL. */
const char *media_check_csm(const uint8_t *file, size_t size, CsmView *view);

/* Read the chunk HITS of a model file that is checked: copy the 15 radii to "out" and return 1, or return 0 when the file is not good or has no
 * HITS chunk. The server and the client call this for hit_mode=model. */
int media_csm_hits(const uint8_t *file, size_t size, float out[15]);

/* The rule for a sound after its header is read: the bytes of a sample (1 or 2), the channels, the rate and the
 * length of the data in bytes. Return 1 when the client takes it. */
int media_wav_rules_ok(int frequency, unsigned bytes_per_sample, unsigned channels, unsigned length);

/* Check a whole WAV file: RIFF and WAVE, the chunk fmt (integer samples) and the chunk data, then the rule above. */
const char *media_check_wav(const uint8_t *file, size_t size);

/* What a good OGG file holds. */
typedef struct MediaOgg {
    int channels, rate;
    int64_t frames; /* the samples of each channel */
} MediaOgg;

/* Check the pages of an OGG file: one stream of Vorbis with no page missing and no byte between them. It does not decode the sound: the decoder of the
 * client does that, with a limit on its memory. Fill "ogg" when it is not NULL. */
const char *media_check_ogg(const uint8_t *file, size_t size, MediaOgg *ogg);

/* The check for a sound file, by its first bytes. */
const char *media_check_sound(const uint8_t *file, size_t size);

/* Largest file of a picture or a sound from a server that the client reads into memory to check it. */
#define MEDIA_PNG_MAX_FILE (16u * 1024u * 1024u)
#define MEDIA_SOUND_MAX_FILE (16u * 1024u * 1024u)

/* Check the structure of a PNG file: the signature, the header and its limits, every chunk with its checksum, the
 * palette for an indexed picture, at least one data chunk, the end chunk last. It does not decode the pixels: the
 * decoder of the client does that, with its own limits. */
const char *media_check_png(const uint8_t *file, size_t size);

#endif /* SR_MEDIA_CHECK_H */
