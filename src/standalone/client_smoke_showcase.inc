/* The showcase scenario: a local tool, not a test. It starts the demo, puts the guns and some other
 * items on the ground in two rows in front of the camera, waits for them to settle and takes a
 * capture. Run it with different mods on (overrosa/mods/active.txt) to compare the models. */
#include <math.h>

/* Game functions of other files. */
uint32_t createitem(int type, const vec3 *pos, const vec3 *vel, const vec3 rot[3]);

enum { SHOWCASE_PER_ROW = 6, SHOWCASE_SETTLE_FRAMES = 70 };

/* A unit vector in the ground plane. */
static void showcase_flat(float x, float z, vec3 *out)
{
    float length = sqrtf(x * x + z * z);

    if (length < 1e-6f)
        length = 1.0f;
    out->x = x / length;
    out->y = 0.0f;
    out->z = z / length;
}

/* On the main thread, between two frames: make the items. */
static void showcase_task(void)
{
    /* The item numbers: AK-47, M-16, MP5, Uzi, Magnum and 9mm, then their magazines and the cell phone. */
    static const int items[2][SHOWCASE_PER_ROW] = {{0, 2, 6, 8, 4, 10}, {1, 3, 7, 9, 11, 23}};
    const vec3 *turn = cl_data_audio_camera.rot;
    vec3 forward, right, rot[3];
    int row, i;

    showcase_flat(-turn[2].x, -turn[2].z, &forward);
    showcase_flat(turn[0].x, turn[0].z, &right);
    /* The long axis of an item is its z axis: lay it along the right vector, upright. */
    rot[2] = right;
    rot[1].x = 0.0f;
    rot[1].y = 1.0f;
    rot[1].z = 0.0f;
    rot[0].x = rot[1].y * rot[2].z - rot[1].z * rot[2].y;
    rot[0].y = rot[1].z * rot[2].x - rot[1].x * rot[2].z;
    rot[0].z = rot[1].x * rot[2].y - rot[1].y * rot[2].x;
    for (row = 0; row < 2; row++)
        for (i = 0; i < SHOWCASE_PER_ROW; i++) {
            float side = ((float)i - (SHOWCASE_PER_ROW - 1) / 2.0f) * 0.8f;
            float distance = 5.2f + (float)row * 1.5f;
            vec3 at, still = {0.0f, 0.0f, 0.0f};

            at.x = cl_data_audio_camera.pos.x + forward.x * distance + right.x * side;
            at.y = cl_data_audio_camera.pos.y - 1.0f;
            at.z = cl_data_audio_camera.pos.z + forward.z * distance + right.z * side;
            createitem(items[row][i], &at, &still, rot);
        }
}

static int showcase(void)
{
    return click("Demo") && wait_screen(game_screen, INPUT_FRAMES, 0, STEP_MS, "level game") &&
           run_on_main(showcase_task) &&
           wait_screen(game_screen, SHOWCASE_SETTLE_FRAMES, 0, STEP_MS, "items settle") && shot("showcase") &&
           leave_game(main_screen);
}

int createhuman(float *pos, float *rot, int player);

/* On the main thread: make one more human three steps in front of the camera, so that the capture shows a body from outside. */
static void skinbody_task(void)
{
    const vec3 *turn = cl_data_audio_camera.rot;
    vec3 forward, at, rot[3];

    showcase_flat(-turn[2].x, -turn[2].z, &forward);
    at.x = cl_data_audio_camera.pos.x + forward.x * 3.0f;
    at.y = cl_data_audio_camera.pos.y - 0.5f;
    at.z = cl_data_audio_camera.pos.z + forward.z * 3.0f;
    /* The human looks at the camera: its z axis points along the view. */
    rot[2].x = forward.x;
    rot[2].y = 0.0f;
    rot[2].z = forward.z;
    rot[1].x = 0.0f;
    rot[1].y = 1.0f;
    rot[1].z = 0.0f;
    rot[0].x = rot[1].y * rot[2].z - rot[1].z * rot[2].y;
    rot[0].y = rot[1].z * rot[2].x - rot[1].x * rot[2].z;
    rot[0].z = rot[1].x * rot[2].y - rot[1].y * rot[2].x;
    createhuman(&at.x, &rot[0].x, 1);
}

/* The skinned body (S5c): start the demo, put a human in front of the camera and take captures. Put the name of the body in SR_SKIN_BODY
 * first. Every human draws the body of that name in place of its own. */
static int skinbody(void)
{
    return click("Demo") && wait_screen(game_screen, INPUT_FRAMES, 0, STEP_MS, "level game") && run_on_main(skinbody_task) &&
           wait_screen(game_screen, SHOWCASE_SETTLE_FRAMES, 0, STEP_MS, "human settles") && shot("skinbody_1") &&
           wait_screen(game_screen, SHOWCASE_SETTLE_FRAMES, 0, STEP_MS, "human moves") && shot("skinbody_2") &&
           leave_game(main_screen);
}
