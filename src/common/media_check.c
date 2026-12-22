#include "media_check.h"

#include <string.h>

static uint32_t word_le(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static uint32_t word_be(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 | (uint32_t)bytes[2] << 8 | (uint32_t)bytes[3];
}

/* ---- models ---- */

/* True when "count" floats from "bytes" are all finite (not infinity and not a not-a-number). */
static int floats_finite(const uint8_t *bytes, size_t count)
{
    size_t i;

    for (i = 0; i < count; i++)
        if ((word_le(bytes + i * 4) & 0x7f800000u) == 0x7f800000u)
            return 0;
    return 1;
}

static float float_le(const uint8_t *bytes);

/* True when "count" floats are finite and none is further from zero than "limit". A skinned model moves its vertices with up to 256 joints
 * on a chain, so a bound on the places keeps the sums of the client finite. */
/* 1 when no axis of the vertices is longer than the limit. The numbers are finite already. */
static int extent_within(const uint8_t *bytes, size_t vertices, float limit)
{
    float low[3], high[3];
    size_t i;
    int k;

    if (vertices == 0)
        return 1;
    for (k = 0; k < 3; k++)
        low[k] = high[k] = float_le(bytes + k * 4);
    for (i = 1; i < vertices; i++)
        for (k = 0; k < 3; k++) {
            const float value = float_le(bytes + (i * 3 + (size_t)k) * 4);

            if (value < low[k])
                low[k] = value;
            if (value > high[k])
                high[k] = value;
        }
    for (k = 0; k < 3; k++)
        if (high[k] - low[k] > limit)
            return 0;
    return 1;
}

static int floats_bounded(const uint8_t *bytes, size_t count, float limit)
{
    size_t i;

    if (!floats_finite(bytes, count))
        return 0;
    for (i = 0; i < count; i++) {
        const float value = float_le(bytes + i * 4);

        if (value > limit || value < -limit)
            return 0;
    }
    return 1;
}

/* True when every number of a list is a vertex number. */
static int indices_ok(const uint8_t *bytes, size_t count, uint32_t vertices)
{
    size_t i;

    for (i = 0; i < count; i++)
        if (word_le(bytes + i * 4) >= vertices)
            return 0;
    return 1;
}

#define TAG(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)

enum { TAG_VERT = TAG('V', 'E', 'R', 'T'), TAG_TRIS = TAG('T', 'R', 'I', 'S'), TAG_TEXC = TAG('T', 'E', 'X', 'C'),
       TAG_SHAD = TAG('S', 'H', 'A', 'D'), TAG_NORM = TAG('N', 'O', 'R', 'M'), TAG_SKEL = TAG('S', 'K', 'E', 'L'),
       TAG_SKIN = TAG('S', 'K', 'I', 'N'), TAG_CLIP = TAG('C', 'L', 'I', 'P'), TAG_HIDE = TAG('H', 'I', 'D', 'E'), TAG_HITS = TAG('H', 'I', 'T', 'S'), TAG_SPRG = TAG('S', 'P', 'R', 'G'), TAG_SPLM = TAG('S', 'P', 'L', 'M') };
enum { HAVE_VERT = 1, HAVE_TRIS = 2, HAVE_TEXC = 4, HAVE_SHAD = 8, HAVE_NORM = 16, HAVE_SKEL = 32, HAVE_SKIN = 64, HAVE_CLIP = 128, HAVE_HIDE = 256, HAVE_HITS = 512, HAVE_SPRG = 1024, HAVE_SPLM = 2048 };

/* ---- skin and clips (slice S5c, layouts in media_check.h) ---- */

static float float_le(const uint8_t *bytes)
{
    const uint32_t word = word_le(bytes);
    float value;

    memcpy(&value, &word, sizeof value);
    return value;
}

/* True when the 4 floats are a unit quaternion within 1 percent. */
static int quaternion_ok(const uint8_t *bytes)
{
    float length = 0.0f;
    int i;

    if (!floats_finite(bytes, 4))
        return 0;
    for (i = 0; i < 4; i++)
        length += float_le(bytes + (size_t)i * 4) * float_le(bytes + (size_t)i * 4);
    return length > 0.98f && length < 1.02f;
}

static const char *check_skeleton(const uint8_t *skel, size_t size, uint32_t *joints, uint32_t *bone_mask)
{
    uint32_t count, i;

    if (size < 4)
        return "the SKEL chunk is too short";
    count = word_le(skel);
    if (count == 0 || count > MEDIA_SKIN_MAX_JOINTS)
        return "the SKEL chunk has no joint or more than 256";
    if (size != 4 + (size_t)count * MEDIA_SKIN_JOINT_SIZE)
        return "the SKEL chunk has a wrong size";
    *bone_mask = 0;
    for (i = 0; i < count; i++) {
        const uint8_t *joint = skel + 4 + (size_t)i * MEDIA_SKIN_JOINT_SIZE;
        const int32_t parent = (int32_t)word_le(joint);
        const uint32_t bone = word_le(joint + 4);

        if (parent < -1 || (parent >= 0 && (uint32_t)parent >= i) || (i == 0 && parent != -1))
            return "a joint has a parent that does not come before it";
        if (bone != MEDIA_SKIN_NO_BONE) {
            if (bone >= MEDIA_SKIN_BONES)
                return "a joint maps to a bone that does not exist";
            if (*bone_mask & (1u << bone))
                return "two joints map to the same bone";
            *bone_mask |= 1u << bone;
        }
        if (!floats_bounded(joint + 8, 3, MEDIA_SKIN_MAX_COORD) || !quaternion_ok(joint + 20))
            return "a joint has a place that is too far or not finite, or a rotation that is not a unit quaternion";
    }
    *joints = count;
    return NULL;
}

static const char *check_skin(const uint8_t *skin, size_t size, uint32_t verts, uint32_t joints)
{
    uint32_t v;

    if (size != (size_t)verts * MEDIA_SKIN_VERTEX_SIZE)
        return "the SKIN chunk has a wrong size";
    for (v = 0; v < verts; v++) {
        const uint8_t *entry = skin + (size_t)v * MEDIA_SKIN_VERTEX_SIZE;
        unsigned sum = 0;
        int k;

        for (k = 0; k < 4; k++) {
            if (entry[k] >= joints)
                return "a vertex uses a joint that does not exist";
            sum += entry[4 + k];
        }
        if (sum != 255)
            return "the weights of a vertex do not sum to 255";
    }
    return NULL;
}

/* Read "keys" keys of "width" floats each. The first float is the time: it rises and stays from 0 to "length". */
static const char *check_keys(const uint8_t *keys, uint32_t count, unsigned width, float length)
{
    float last = -1.0f;
    uint32_t k;

    for (k = 0; k < count; k++) {
        const uint8_t *key = keys + (size_t)k * width * 4;
        const float time = float_le(key);

        if (!floats_finite(key, width) || (width == 4 && !floats_bounded(key + 4, 3, MEDIA_SKIN_MAX_COORD)))
            return "a key of a clip is not finite or too far";
        if (time < 0.0f || time > length || time <= last)
            return "the times of a track do not rise inside the length of the clip";
        last = time;
        if (width == 5 && !quaternion_ok(key + 4))
            return "a rotation key of a clip is not a unit quaternion";
    }
    return NULL;
}

/* The chunk SPLM: a count that equals the number of chains, then one angle in degrees for each chain. */
static const char *check_spring_limits(const uint8_t *splm, size_t size, uint32_t springs)
{
    uint32_t i;

    if (size != 4 + (size_t)springs * 4 || word_le(splm) != springs)
        return "the SPLM chunk has a wrong size or a wrong chain count";
    for (i = 0; i < springs; i++) {
        const float degrees = float_le(splm + 4 + (size_t)i * 4);

        if (!(degrees == 0.0f || (degrees >= MEDIA_SPLM_MIN_DEGREES && degrees <= MEDIA_SPLM_MAX_DEGREES)))
            return "an angle of the SPLM chunk is out of range";
    }
    return NULL;
}

/* The chunk SPRG. skel is the SKEL chunk, which is checked already: joint j starts at skel + 4 + 36 * j (parent, then bone). */
static const char *check_springs(const uint8_t *sprg, size_t size, const uint8_t *skel, uint32_t joints, uint32_t *springs)
{
    uint8_t moves[MEDIA_SKIN_MAX_JOINTS] = {0}, pivot[MEDIA_SKIN_MAX_JOINTS] = {0};
    uint32_t chain_masks[MEDIA_SPRG_MAX_CHAINS];
    size_t at = 4;
    uint32_t count, c, k, colliders, used = 0;

    if (size < 4)
        return "the SPRG chunk is too short";
    count = word_le(sprg);
    if (count == 0 || count > MEDIA_SPRG_MAX_CHAINS)
        return "the SPRG chunk has no chain or more than 64";
    for (c = 0; c < count; c++) {
        uint32_t n, previous = 0, mask;
        float stiffness, drag, gravity;

        if (size - at < 20)
            return "a chain of the SPRG chunk is cut";
        n = word_le(sprg + at);
        stiffness = float_le(sprg + at + 4);
        drag = float_le(sprg + at + 8);
        gravity = float_le(sprg + at + 12);
        mask = word_le(sprg + at + 16);
        at += 20;
        chain_masks[c] = mask;
        if (n < 2 || n > MEDIA_SPRG_MAX_JOINTS)
            return "a chain has fewer than 2 joints or more than 16";
        if (!(stiffness >= 0.0f && stiffness <= 4.0f) || !(drag >= 0.0f && drag <= 1.0f) || !(gravity >= 0.0f && gravity <= 20.0f))
            return "a number of a chain is out of range";
        if (size - at < (size_t)n * 4)
            return "the joints of a chain are cut";
        for (k = 0; k < n; k++) {
            const uint32_t joint = word_le(sprg + at + k * 4);

            if (joint >= joints)
                return "a chain uses a joint that does not exist";
            if (k == 0) {
                pivot[joint] = 1;
            } else {
                const uint8_t *entry = skel + 4 + (size_t)joint * MEDIA_SKIN_JOINT_SIZE;

                if (word_le(entry) != previous)
                    return "a joint of a chain is not a child of the joint before it";
                if (word_le(entry + 4) != 0xffffffffu)
                    return "a joint that moves in a chain has a bone of the game";
                if (moves[joint])
                    return "a joint is in two chains";
                moves[joint] = 1;
            }
            previous = joint;
        }
        at += (size_t)n * 4;
    }
    if (size - at < 4)
        return "the SPRG chunk has no collider count";
    colliders = word_le(sprg + at);
    at += 4;
    if (colliders > MEDIA_SPRG_MAX_COLLIDERS)
        return "the SPRG chunk has more than 32 colliders";
    if ((size - at) / 20 < colliders)
        return "the colliders of the SPRG chunk are cut";
    for (k = 0; k < colliders; k++) {
        const uint8_t *entry = sprg + at + (size_t)k * 20;
        int j;

        if (word_le(entry) >= joints)
            return "a collider is on a joint that does not exist";
        for (j = 0; j < 3; j++) {
            const float offset = float_le(entry + 4 + j * 4);

            if (!(offset >= -4.0f && offset <= 4.0f))
                return "the offset of a collider is out of range";
        }
        if (!(float_le(entry + 16) >= 0.005f && float_le(entry + 16) <= 1.0f))
            return "the radius of a collider is out of range";
    }
    at += (size_t)colliders * 20;
    for (c = 0; c < count; c++)
        used |= chain_masks[c];
    if (colliders < 32 && (used >> colliders) != 0)
        return "a chain uses a collider that does not exist";
    if (at != size)
        return "the SPRG chunk has bytes after its last collider";
    for (k = 0; k < joints; k++)
        if (moves[k] && pivot[k])
            return "a joint that moves is the pivot of a chain";
    *springs = count;
    return NULL;
}

static const char *check_clips(const uint8_t *clip, size_t size, uint32_t joints, uint32_t *clips)
{
    size_t at = 4;
    uint32_t count, c, t, k;
    char names[MEDIA_CLIP_MAX_CLIPS][MEDIA_CLIP_NAME_SIZE];

    if (size < 4)
        return "the CLIP chunk is too short";
    count = word_le(clip);
    if (count == 0 || count > MEDIA_CLIP_MAX_CLIPS)
        return "the CLIP chunk has no clip or more than 16";
    for (c = 0; c < count; c++) {
        uint32_t tracks;
        uint8_t used[MEDIA_SKIN_MAX_JOINTS] = {0};
        float length;

        if (size - at < MEDIA_CLIP_NAME_SIZE + 8)
            return "a clip is cut";
        memcpy(names[c], clip + at, MEDIA_CLIP_NAME_SIZE);
        for (k = 0; k < MEDIA_CLIP_NAME_SIZE && names[c][k] != 0; k++)
            if (!((names[c][k] >= 'a' && names[c][k] <= 'z') || (names[c][k] >= '0' && names[c][k] <= '9') || names[c][k] == '_'))
                return "the name of a clip has a character that is not allowed";
        if (names[c][0] == 0)
            return "a clip has no name";
        for (; k < MEDIA_CLIP_NAME_SIZE; k++)
            if (names[c][k] != 0)
                return "the name of a clip has bytes after its end";
        for (k = 0; k < c; k++)
            if (memcmp(names[k], names[c], MEDIA_CLIP_NAME_SIZE) == 0)
                return "two clips have the same name";
        length = float_le(clip + at + MEDIA_CLIP_NAME_SIZE);
        tracks = word_le(clip + at + MEDIA_CLIP_NAME_SIZE + 4);
        if (!floats_finite(clip + at + MEDIA_CLIP_NAME_SIZE, 1) || length < MEDIA_CLIP_MIN_SECONDS || length > MEDIA_CLIP_MAX_SECONDS)
            return "the length of a clip is out of range";
        if (tracks > joints)
            return "a clip has more tracks than joints";
        at += MEDIA_CLIP_NAME_SIZE + 8;
        for (t = 0; t < tracks; t++) {
            uint32_t joint, rot_keys, pos_keys;
            size_t need;
            const char *why;

            if (size - at < 12)
                return "a track is cut";
            joint = word_le(clip + at);
            rot_keys = word_le(clip + at + 4);
            pos_keys = word_le(clip + at + 8);
            at += 12;
            if (joint >= joints)
                return "a track uses a joint that does not exist";
            if (used[joint])
                return "a clip has two tracks for one joint";
            used[joint] = 1;
            if (rot_keys > MEDIA_CLIP_MAX_KEYS || pos_keys > MEDIA_CLIP_MAX_KEYS)
                return "a track has more than 256 keys";
            need = (size_t)rot_keys * 20 + (size_t)pos_keys * 16;
            if (size - at < need)
                return "the keys of a track are cut";
            why = check_keys(clip + at, rot_keys, 5, length);
            if (why == NULL)
                why = check_keys(clip + at + (size_t)rot_keys * 20, pos_keys, 4, length);
            if (why != NULL)
                return why;
            at += need;
        }
    }
    if (at != size)
        return "the CLIP chunk has bytes after its last clip";
    *clips = count;
    return NULL;
}

static const char *check_csm1(const uint8_t *file, size_t size, CsmView *view)
{
    uint32_t verts, tris;
    size_t expected;
    const uint8_t *at;

    if (size < MEDIA_CSM1_HEADER_SIZE)
        return "the model file is too short";
    verts = word_le(file + 8);
    tris = word_le(file + 16);
    if (verts == 0 || verts > MEDIA_CSM_MAX_VERTS || tris == 0 || tris > MEDIA_CSM_MAX_TRIS)
        return "the model has no vertex or no triangle, or more than 8192 vertices or 8192 triangles";
    expected = MEDIA_CSM1_HEADER_SIZE + (size_t)3 * MEDIA_CSM_VEC_SIZE * ((size_t)verts + tris);
    if (size != expected)
        return "the size of the model file does not fit its counts";
    at = file + MEDIA_CSM1_HEADER_SIZE;
    if (!floats_finite(at, (size_t)verts * 9))
        return "a number of the model is not finite";
    if (!indices_ok(at + (size_t)verts * 3 * MEDIA_CSM_VEC_SIZE, (size_t)tris * 3, verts))
        return "a triangle uses a vertex that does not exist";
    if (view != NULL) {
        memset(view, 0, sizeof *view);
        view->version = 1;
        view->verts = verts;
        view->tris = tris;
        view->vert = at;
        view->normal = at + (size_t)verts * MEDIA_CSM_VEC_SIZE;
        view->tangent = at + (size_t)verts * 2 * MEDIA_CSM_VEC_SIZE;
        view->tri = at + (size_t)verts * 3 * MEDIA_CSM_VEC_SIZE;
        view->vert_size = (size_t)verts * MEDIA_CSM_VEC_SIZE;
        view->tri_size = (size_t)tris * MEDIA_CSM_VEC_SIZE;
    }
    return NULL;
}

static const char *check_csm2(const uint8_t *file, size_t size, CsmView *view)
{
    const uint8_t *vert = NULL, *tris = NULL, *texc = NULL, *shad = NULL, *norm = NULL, *skel = NULL, *skin = NULL, *clip = NULL, *hide = NULL, *hits = NULL, *sprg = NULL, *splm = NULL;
    size_t vert_size = 0, tris_size = 0, texc_size = 0, shad_size = 0, norm_size = 0, skel_size = 0, skin_size = 0, clip_size = 0, hide_size = 0, hits_size = 0, sprg_size = 0, splm_size = 0;
    uint32_t joints = 0, clips = 0, springs = 0, bone_mask = 0;
    unsigned have = 0;
    size_t at = MEDIA_CSM2_HEADER_SIZE, i;
    uint32_t verts, count, t;
    int smooth = 0;

    if (size > MEDIA_CSM2_MAX_FILE)
        return "the model file is above 1 MB";
    while (at < size) {
        uint32_t tag, length;
        unsigned bit = 0;
        const uint8_t **data = NULL;
        size_t *data_size = NULL;

        if (size - at < 8)
            return "a chunk of the model is cut";
        tag = word_le(file + at);
        length = word_le(file + at + 4);
        at += 8;
        if (length > size - at)
            return "a chunk of the model is longer than the file";
        if (tag == TAG_VERT) { bit = HAVE_VERT; data = &vert; data_size = &vert_size; }
        else if (tag == TAG_TRIS) { bit = HAVE_TRIS; data = &tris; data_size = &tris_size; }
        else if (tag == TAG_TEXC) { bit = HAVE_TEXC; data = &texc; data_size = &texc_size; }
        else if (tag == TAG_SHAD) { bit = HAVE_SHAD; data = &shad; data_size = &shad_size; }
        else if (tag == TAG_NORM) { bit = HAVE_NORM; data = &norm; data_size = &norm_size; }
        else if (tag == TAG_SKEL) { bit = HAVE_SKEL; data = &skel; data_size = &skel_size; }
        else if (tag == TAG_SKIN) { bit = HAVE_SKIN; data = &skin; data_size = &skin_size; }
        else if (tag == TAG_CLIP) { bit = HAVE_CLIP; data = &clip; data_size = &clip_size; }
        else if (tag == TAG_HIDE) { bit = HAVE_HIDE; data = &hide; data_size = &hide_size; }
        else if (tag == TAG_SPRG) { bit = HAVE_SPRG; data = &sprg; data_size = &sprg_size; }
        else if (tag == TAG_SPLM) { bit = HAVE_SPLM; data = &splm; data_size = &splm_size; }
        else if (tag == TAG_HITS) { bit = HAVE_HITS; data = &hits; data_size = &hits_size; }
        if (bit != 0) {
            if (have & bit)
                return "the model has the same chunk twice";
            have |= bit;
            *data = file + at;
            *data_size = length;
        }
        at += length;
    }
    if ((have & (HAVE_VERT | HAVE_TRIS)) != (HAVE_VERT | HAVE_TRIS))
        return "the model has no VERT chunk or no TRIS chunk";
    if (vert_size == 0 || vert_size % 12 != 0 || tris_size == 0 || tris_size % 12 != 0)
        return "the VERT or TRIS chunk has a wrong size";
    verts = (uint32_t)(vert_size / 12);
    count = (uint32_t)(tris_size / 12);
    if (verts > MEDIA_CSM_MAX_VERTS || count > MEDIA_CSM_MAX_TRIS)
        return "the model has more than 8192 vertices or 8192 triangles";
    if (!floats_finite(vert, (size_t)verts * 3))
        return "a number of the model is not finite";
    for (i = 0; i < (size_t)count * 3; i++)
        if (word_le(tris + i * 4) >= verts)
            return "a triangle uses a vertex that does not exist";
    if (have & HAVE_TEXC) {
        if (texc_size != (size_t)count * 24 || !floats_finite(texc, (size_t)count * 6))
            return "the TEXC chunk has a wrong size or a number that is not finite";
    }
    if (have & HAVE_SHAD) {
        if (shad_size != (size_t)count * 4)
            return "the SHAD chunk has a wrong size";
        for (t = 0; t < count; t++) {
            int32_t shading = (int32_t)word_le(shad + (size_t)t * 4);

            if (shading < MEDIA_CSM2_FLAT || shading > 2)
                return "a shading number of the model is out of range";
            if (shading != MEDIA_CSM2_FLAT)
                smooth = 1;
        }
    }
    if (have & HAVE_NORM) {
        if (norm_size != (size_t)verts * 12 || !floats_finite(norm, (size_t)verts * 3))
            return "the NORM chunk has a wrong size or a number that is not finite";
    }
    if (have & HAVE_HIDE) {
        const uint32_t masks = hide_size >= 4 ? word_le(hide) : 0;

        if (masks == 0 || masks > MEDIA_HIDE_MAX_MASKS || hide_size != 4 + (size_t)masks * 4 + count)
            return "the HIDE chunk has a wrong size";
        for (t = 0; t < masks; t++)
            if (word_le(hide + 4 + (size_t)t * 4) == 0)
                return "a mask of the HIDE chunk has no part";
        for (t = 0; t < count; t++)
            if (hide[4 + (size_t)masks * 4 + t] > masks)
                return "a triangle of the HIDE chunk has a mask that does not exist";
    }
    if (have & HAVE_HITS) {
        unsigned k;

        if (hits_size != MEDIA_HITS_SIZE)
            return "the HITS chunk has a wrong size";
        for (k = 0; k < 15; k++) {
            uint32_t bits = word_le(hits + 4 * k);
            float radius;

            memcpy(&radius, &bits, 4);
            if (!(radius >= MEDIA_HITS_MIN && radius <= MEDIA_HITS_MAX))
                return "a hit radius of the HITS chunk is out of range";
        }
    }
    if (have & (HAVE_SKIN | HAVE_CLIP | HAVE_SPRG)) {
        if (!(have & HAVE_SKEL))
            return "the model has a SKIN, CLIP or SPRG chunk and no SKEL chunk";
    }
    if (have & HAVE_SKEL) {
        const char *why = check_skeleton(skel, skel_size, &joints, &bone_mask);

        if (why == NULL && !floats_bounded(vert, (size_t)verts * 3, MEDIA_SKIN_MAX_COORD))
            why = "a vertex of a skinned model is too far from the origin";
        if (why == NULL && !extent_within(vert, verts, MEDIA_SKIN_MAX_EXTENT))
            why = "a skinned model is larger than the limit of its size";
        if (why == NULL && (have & HAVE_SKIN))
            why = check_skin(skin, skin_size, verts, joints);
        if (why == NULL && (have & HAVE_CLIP))
            why = check_clips(clip, clip_size, joints, &clips);
        if (why == NULL && (have & HAVE_SPRG))
            why = check_springs(sprg, sprg_size, skel, joints, &springs);
        if (why == NULL && (have & HAVE_SPLM))
            why = !(have & HAVE_SPRG) ? "the model has an SPLM chunk and no SPRG chunk" : check_spring_limits(splm, splm_size, springs);
        if (why != NULL)
            return why;
    }
    if (view != NULL) {
        memset(view, 0, sizeof *view);
        view->version = 2;
        view->skel = skel;
        view->skel_size = skel_size;
        view->skin = skin;
        view->skin_size = skin_size;
        view->clip = clip;
        view->clip_size = clip_size;
        view->joints = joints;
        view->clips = clips;
        view->bone_mask = bone_mask;
        view->have_skel = (have & HAVE_SKEL) != 0;
        view->have_skin = (have & HAVE_SKIN) != 0;
        view->have_clip = (have & HAVE_CLIP) != 0;
        view->verts = verts;
        view->tris = count;
        view->vert = vert;
        view->tri = tris;
        view->vert_size = vert_size;
        view->tri_size = tris_size;
        view->texc = texc;
        view->texc_size = texc_size;
        view->have_texc = (have & HAVE_TEXC) != 0;
        view->shad = shad;
        view->shad_size = shad_size;
        view->have_shad = (have & HAVE_SHAD) != 0;
        view->normal = norm;
        view->normal_size = norm_size;
        view->have_normal = (have & HAVE_NORM) != 0;
        view->smooth = smooth;
        if (have & HAVE_HIDE) {
            view->hide_count = word_le(hide);
            view->hide_masks = hide + 4;
            view->hide = hide + 4 + (size_t)view->hide_count * 4;
        }
        view->have_hide = (have & HAVE_HIDE) != 0;
        view->hits = hits;
        view->spring = sprg;
        view->spring_size = sprg_size;
        view->springs = springs;
        view->have_spring = (have & HAVE_SPRG) != 0;
        view->have_hits = (have & HAVE_HITS) != 0;
        view->spring_limit = splm;
        view->have_spring_limit = (have & HAVE_SPLM) != 0;
    }
    return NULL;
}

int media_csm_hits(const uint8_t *file, size_t size, float out[15])
{
    CsmView view;
    unsigned k;

    if (media_check_csm(file, size, &view) != NULL || !view.have_hits)
        return 0;
    for (k = 0; k < 15; k++) {
        const uint32_t bits = word_le(view.hits + 4 * k);

        memcpy(&out[k], &bits, 4);
    }
    return 1;
}

const char *media_check_csm(const uint8_t *file, size_t size, CsmView *view)
{
    if (file == NULL || size < 8 || memcmp(file, "CSMo", 4) != 0)
        return "the file is not a model (CSMo)";
    if (word_le(file + 4) == 1)
        return check_csm1(file, size, view);
    if (word_le(file + 4) == 2)
        return check_csm2(file, size, view);
    return "the version of the model file is not 1 or 2";
}

/* ---- sounds ---- */

int media_wav_rules_ok(int frequency, unsigned bytes_per_sample, unsigned channels, unsigned length)
{
    unsigned long long limit;

    if (channels != 1 || (bytes_per_sample != 1 && bytes_per_sample != 2))
        return 0;
    if (frequency < MEDIA_WAV_MIN_RATE || frequency > MEDIA_WAV_MAX_RATE)
        return 0;
    limit = (unsigned long long)frequency * bytes_per_sample * MEDIA_WAV_MAX_SECONDS;
    return length >= bytes_per_sample && length <= limit;
}

const char *media_check_wav(const uint8_t *file, size_t size)
{
    size_t at = 12;
    int have_format = 0, have_data = 0;
    unsigned channels = 0, bits = 0, data_length = 0;
    int rate = 0;

    if (file == NULL || size < 12 || memcmp(file, "RIFF", 4) != 0 || memcmp(file + 8, "WAVE", 4) != 0)
        return "the file is not a WAV sound (RIFF and WAVE)";
    while (at + 8 <= size) {
        uint32_t length = word_le(file + at + 4);
        const uint8_t *body = file + at + 8;
        size_t room = size - (at + 8);

        if (memcmp(file + at, "fmt ", 4) == 0) {
            if (length < 16 || length > room)
                return "the fmt chunk of the sound is cut";
            if (word_le(body) % 65536u != 1)
                return "the sound has samples that are not integers (PCM)";
            channels = (unsigned)(body[2] | body[3] << 8);
            rate = (int)word_le(body + 4);
            bits = (unsigned)(body[14] | body[15] << 8);
            have_format = 1;
        } else if (memcmp(file + at, "data", 4) == 0) {
            if (length > room)
                return "the data chunk of the sound is cut";
            data_length = length;
            have_data = 1;
            break;
        }
        if (length > room)
            return "a chunk of the sound is longer than the file";
        at += 8 + (size_t)length + (length & 1u);
    }
    if (!have_format || !have_data)
        return "the sound has no fmt chunk or no data chunk";
    if (bits != 8 && bits != 16)
        return "the sound has samples that are not 8 or 16 bit";
    if (!media_wav_rules_ok(rate, bits / 8, channels, data_length))
        return "the sound is not mono, or has a rate outside 4000 to 96000 Hz, or is empty or longer than 30 seconds";
    return NULL;
}

/* ---- pictures ---- */

static uint32_t crc_table[256];

static void crc_init(void)
{
    uint32_t n, k;

    /* The entry 1 comes after the entries 2 to 255 (the entry 0 is zero), so a thread that finds it set can use the table. */
    if (*(volatile uint32_t *)&crc_table[1] != 0)
        return;
    for (n = 255; n > 0; n--) {
        uint32_t c = n;

        for (k = 0; k < 8; k++)
            c = (c & 1u) ? 0xedb88320u ^ (c >> 1) : c >> 1;
        *(volatile uint32_t *)&crc_table[n] = c;
    }
}

static uint32_t crc_of(const uint8_t *bytes, size_t count)
{
    uint32_t c = 0xffffffffu;
    size_t i;

    for (i = 0; i < count; i++)
        c = crc_table[(c ^ bytes[i]) & 0xffu] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

/* The decoder of the client takes 8 bit samples and the color types 0, 2, 3, 4 and 6. */
static int png_depth_ok(unsigned color, unsigned depth)
{
    return depth == 8 && (color == 0 || color == 2 || color == 3 || color == 4 || color == 6);
}

const char *media_check_png(const uint8_t *file, size_t size)
{
    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    size_t at = 8;
    int first = 1, have_palette = 0, have_data = 0, ended = 0;
    unsigned color = 0;

    if (file == NULL || size < 8 + 12 + 13 || memcmp(file, signature, 8) != 0)
        return "the file is not a PNG picture";
    crc_init();
    while (at < size) {
        uint32_t length;
        const uint8_t *chunk;

        if (ended)
            return "the PNG has bytes after its end chunk";
        if (size - at < 12)
            return "a chunk of the PNG is cut";
        length = word_be(file + at);
        if (length > 0x7fffffffu || (size_t)length > size - at - 12)
            return "a chunk of the PNG is longer than the file";
        chunk = file + at + 4;
        if (word_be(chunk + 4 + length) != crc_of(chunk, 4 + (size_t)length))
            return "a chunk of the PNG has a wrong checksum";
        if (first) {
            uint32_t width, height;

            if (memcmp(chunk, "IHDR", 4) != 0 || length != 13)
                return "the PNG does not start with its header";
            width = word_be(chunk + 4);
            height = word_be(chunk + 8);
            color = chunk[13];
            if (width == 0 || height == 0 || width > MEDIA_PNG_MAX_SIDE || height > MEDIA_PNG_MAX_SIDE)
                return "the picture is empty or above 4096 by 4096";
            if (!png_depth_ok(color, chunk[12]) || chunk[14] != 0 || chunk[15] != 0 || chunk[16] > 1)
                return "the PNG is not 8 bit, or has a color type or a method that the client does not read";
            first = 0;
        } else if (memcmp(chunk, "IHDR", 4) == 0) {
            return "the PNG has two headers";
        } else if (memcmp(chunk, "PLTE", 4) == 0) {
            if (have_data || have_palette || length == 0 || length % 3 != 0 || length > 768)
                return "the palette of the PNG is wrong";
            have_palette = 1;
        } else if (memcmp(chunk, "IDAT", 4) == 0) {
            have_data = 1;
        } else if (memcmp(chunk, "IEND", 4) == 0) {
            if (length != 0)
                return "the end chunk of the PNG is not empty";
            ended = 1;
        } else if ((chunk[0] & 0x20u) == 0) {
            /* A critical chunk that the decoder does not know. */
            return "the PNG has a critical chunk that the client does not know";
        }
        at += 12 + (size_t)length;
    }
    if (!ended)
        return "the PNG has no end chunk";
    if (!have_data)
        return "the PNG has no picture data";
    if (color == 3 && !have_palette)
        return "an indexed PNG has no palette";
    return NULL;
}

/* ---- compressed pictures ---- */

#define DDS_SIGNATURE TAG('D', 'D', 'S', ' ')
#define DDS_HEADER_BYTES 124u
#define DDSD_REQUIRED 0x1007u /* caps, height, width, pixel format */
#define DDSD_MIPMAPCOUNT 0x20000u
#define DDSD_LINEARSIZE 0x80000u
#define DDPF_FOURCC 0x4u
#define DDSCAPS_COMPLEX 0x8u
#define DDSCAPS_TEXTURE 0x1000u
#define DDSCAPS_MIPMAP 0x400000u

size_t media_dds_level_size(uint32_t width, uint32_t height, int format)
{
    size_t blocks = (size_t)((width + 3u) / 4u) * (size_t)((height + 3u) / 4u);

    return blocks * (format == MEDIA_DDS_DXT1 ? 8u : 16u);
}

const char *media_check_dds(const uint8_t *file, size_t size, DdsView *view)
{
    uint32_t flags, width, height, count, caps, fourcc, w, h;
    unsigned level, most;
    int format;
    size_t at = MEDIA_DDS_HEADER_SIZE;

    if (size < MEDIA_DDS_HEADER_SIZE)
        return "the DDS file is shorter than its header";
    if (word_le(file) != DDS_SIGNATURE)
        return "the file does not start with DDS";
    if (word_le(file + 4) != DDS_HEADER_BYTES)
        return "the DDS header has a wrong size";
    flags = word_le(file + 8);
    if ((flags & DDSD_REQUIRED) != DDSD_REQUIRED)
        return "the DDS header lacks the size or the pixel format";
    /* The pitch, the depth and the reserved words are not read, so a flag for a volume is refused. */
    if ((flags & ~(DDSD_REQUIRED | DDSD_MIPMAPCOUNT | DDSD_LINEARSIZE)) != 0)
        return "the DDS header has a flag that the client does not read";
    height = word_le(file + 12);
    width = word_le(file + 16);
    if (width == 0 || height == 0 || width > MEDIA_PNG_MAX_SIDE || height > MEDIA_PNG_MAX_SIDE)
        return "the picture is empty or above 4096 by 4096";
    if ((width & (width - 1u)) != 0 || (height & (height - 1u)) != 0)
        return "a side of the compressed picture is not a power of two";
    if (word_le(file + 76) != 32u || (word_le(file + 80) & DDPF_FOURCC) == 0)
        return "the DDS file has no four character format";
    fourcc = word_le(file + 84);
    if (fourcc == TAG('D', 'X', 'T', '1'))
        format = MEDIA_DDS_DXT1;
    else if (fourcc == TAG('D', 'X', 'T', '5'))
        format = MEDIA_DDS_DXT5;
    else
        return "the DDS format is not DXT1 or DXT5";
    caps = word_le(file + 108);
    if ((caps & DDSCAPS_TEXTURE) == 0 || (caps & ~(DDSCAPS_TEXTURE | DDSCAPS_COMPLEX | DDSCAPS_MIPMAP)) != 0)
        return "the DDS caps are not those of a plain picture";
    if (word_le(file + 112) != 0)
        return "the DDS file is a cube map or a volume";
    count = (flags & DDSD_MIPMAPCOUNT) != 0 ? word_le(file + 28) : 1u;
    most = 1;
    for (w = width > height ? width : height; w > 1u; w >>= 1)
        most++;
    if (count == 0 || count > most || count > MEDIA_DDS_MAX_LEVELS)
        return "the DDS file has a wrong number of levels";
    w = width;
    h = height;
    for (level = 0; level < count; level++) {
        size_t length = media_dds_level_size(w, h, format);

        if (length > size - at)
            return "the DDS file is shorter than its levels";
        if (view != NULL) {
            view->level[level] = file + at;
            view->level_size[level] = length;
        }
        at += length;
        w = w > 1u ? w >> 1 : 1u;
        h = h > 1u ? h >> 1 : 1u;
    }
    if (at != size)
        return "the DDS file has bytes after its last level";
    if (view != NULL) {
        view->width = width;
        view->height = height;
        view->levels = count;
        view->format = format;
    }
    return NULL;
}

