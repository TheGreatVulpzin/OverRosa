/* The scenario "script": the steps come from a text file (SR_SMOKE_SCRIPT), so a new capture needs no new build of the client. The grammar is
 * checked before the first step runs, and tools/smoke_script.py checks the same grammar for the files of tools/smoke.
 *
 *   # comment                   a line that starts with # or is empty does nothing
 *   env NAME=VALUE              set an environment variable of the process (for example SR_SKIN_BODY=ds)
 *   click TEXT                  click the menu item with this text
 *   wait FRAMES                 wait until the game screen shows, then for this many frames (use it after "click Demo")
 *   spawn_human DISTANCE DOWN   one more human, DISTANCE units in front of the camera and DOWN units under it, facing the camera
 *   shot NAME                   take a capture
 *   spawn_car N                 N cars (the first six kinds in turn) in rows in front of the camera, for a scene with more load
 *   spawn_crowd N               N humans with no player in rows in front of the camera, for a scene with more load
 *   teleport DX DY DZ           move the local human by DX DY DZ (world axes, in units) from where it is now. Every bone moves by the same
 *                               amount and keeps its speed, so the body is whole at the new place. Use a wait after it so the body settles.
 *   gametype N                  set the game mode (0 and 2 are the demos, 3 the round, 4 the world) before the host screen starts the game. Use it
 *                               between "click Host" and the last "click Start"
 *   look YAW PITCH              turn the view of the local player, in degrees (yaw -180 to 180, pitch -90 to 90, a negative pitch looks up)
 *   aim                         raise the held weapon, as the mouse wheel does twice
 *   view first|third            third is the debug view of the key X: the camera is 4 units behind the head and does not turn, so a turn
 *                               of the player (look, sweep) shows the body from other sides
 *   freecam sky YAW PITCH UP    put the free camera still UP units above the local human (0 to 2000), turned to YAW and PITCH degrees (a positive
 *                               pitch looks down), to see much of the city at once
 *   freecam fly DX DY DZ FRAMES [YAW]
 *                               move the free camera by DX DY DZ (world units) in FRAMES frames, one small step for each frame, and turn it by
 *                               YAW degrees in the same time. It flies over the city, so the view changes in every frame
 *   freecam orbit FRAMES FRACTION UP PITCH PHASE TURN
 *                               circle the free camera around the centre of the city, looking at it, in FRAMES frames. The circle has FRACTION of
 *                               the half size of the city as radius. UP is the height above the human, PITCH the angle down in degrees, PHASE
 *                               where on the circle the camera starts (0 to 1 of a full turn) and TURN how much of the circle it goes (1 is all)
 *   freecam ANGLE DIST UP       switch to the free camera and put it DIST units from the shoulder of the local player, UP units above it, at
 *                               ANGLE degrees around the player (0 is behind the player, 90 is its left side), looking at the shoulder.
 *                               "view first" or "view third" gives the view of the player back.
 *   turn DEGREES FRAMES RAMP [NAME EVERY]
 *                               turn the player by DEGREES in FRAMES frames, one small turn for each frame. RAMP is snap (all at the first
 *                               frame), linear (the same turn every frame) or smooth (slow, fast, slow). With NAME and EVERY, take a capture
 *                               named NAME_0, NAME_1, and so on, at the start and then after every EVERY frames. This is the turn that a player
 *                               makes with the mouse, so use it to test things that follow the body (hair, a tail).
 *   keys KEYS FRAMES [NAME EVERY]
 *                               hold keys for FRAMES frames. KEYS is w, a, s, d, space, 1 (first team), r (spawn) and shift (run) joined with +, or none. With NAME and EVERY, take a
 *                               capture named NAME_0, NAME_1, and so on, at the start and after every EVERY frames. If a freecam step came
 *                               before, the free camera follows the player in each frame, so a walk and a jump stay in the picture.
 *   hold KEYS                   hold the keys from now on, until the next hold. It does not wait, so a turn or a wait that follows runs with the
 *                               keys down (walk and turn together). hold none lets go of them.
 *   mark NAME                   start a part of the script with this name, as a marker on a timeline. The captures of record are named NAME_0,
 *                               NAME_1, and so on, so tools/make_storyboard.py --parts finds each part by its name and writes it on the picture
 *   record start EVERY          from now on, take a capture every EVERY frames, in every step that waits (wait, turn, keys), with a capture at
 *                               this point. record stop ends it. A script can have several starts and stops, and the frames between a stop and
 *                               the next start are not captured. A mark while the record is on also takes a capture, at the start of the part.
 *   sweep NAME STEP COUNT       COUNT captures named NAME_0, NAME_1, and so on. Before each one after the first, turn the player STEP degrees
 *   leave                       leave the game for the main menu
 *   leave editor                leave a building of the editor (click Editor, click a building) for the list and then for the main menu
 */
int createhuman(float *pos, float *rot, int player);
int createobject(int type, const vec3 *pos, const vec3 *vel, const vec3 rot[3], int color);

enum { SCRIPT_MAX_LINES = 256, SCRIPT_LINE_SIZE = 160 };

typedef struct ScriptStep {
    char word[16];
    char text[SCRIPT_LINE_SIZE];
    float a, b, c, d, e;
    int count;
    int every;
} ScriptStep;

static ScriptStep script_steps[SCRIPT_MAX_LINES];
static int script_count;
static float script_human_distance, script_human_down;
static float script_teleport[3];
static int script_spawn_count, script_gametype;
static float script_yaw, script_pitch, script_turn;
static int script_third, script_view_player;
static float script_cam_angle, script_cam_dist, script_cam_up;
static int script_cam_follow;
static float script_fly[3], script_fly_yaw;
static float script_orbit[6];
static int script_orbit_frame, script_orbit_frames;
static float script_orbit_ground;
static int script_record_every, script_record_since, script_record_count;
static char script_mark_name[40] = "rec";

/* The captures of record: called after each frame of a step. */
static int script_tick(void)
{
    char name[SCRIPT_LINE_SIZE + 8];

    if (script_record_every <= 0 || ++script_record_since < script_record_every)
        return 1;
    script_record_since = 0;
    snprintf(name, sizeof name, "%s_%d", script_mark_name, script_record_count++);
    return shot(name);
}

enum { SCRIPT_KEY_X = 27 };

static Player *script_player(void)
{
    return &sr_players[cl_data_audio_camera.player];
}

/* On the main thread: set the view angles of the local player. */
static void script_look_task(void)
{
    Player *player = script_player();

    player->yaw = script_yaw;
    player->input_pitch = script_pitch;
}

/* On the main thread: turn the local player by script_turn radians. */
static void script_turn_task(void)
{
    Player *player = script_player();

    player->yaw += script_turn;
    if (player->yaw < -3.14159265f)
        player->yaw += 6.28318531f;
    if (player->yaw > 3.14159265f)
        player->yaw -= 6.28318531f;
}

/* On the main thread: the free camera looks at the shoulder of the local human from a place on a circle around it. */
static void script_freecam_task(void)
{
    const int human_id = sr_players[cl_data_audio_camera.player >= 0 ? cl_data_audio_camera.player : 0].human_id;
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];
    const Human *human;
    float target[3], yaw_of_human, dx, dz, flat;

    if (human_id < 0)
        return;
    if (cl_data_audio_camera.player >= 0)
        script_view_player = cl_data_audio_camera.player;
    human = &sr_humans[human_id];
    target[0] = human->bones[2].pos.x;
    target[1] = human->bones[2].pos.y - 0.3f;
    target[2] = human->bones[2].pos.z;
    /* "Behind" is the side opposite to where the human looks, from its yaw. */
    yaw_of_human = sr_players[cl_data_audio_camera.player >= 0 ? cl_data_audio_camera.player : 0].yaw;
    camera->pos.x = target[0] - sinf(yaw_of_human + script_cam_angle) * script_cam_dist;
    camera->pos.z = target[2] + cosf(yaw_of_human + script_cam_angle) * script_cam_dist;
    camera->pos.y = target[1] + script_cam_up;
    dx = target[0] - camera->pos.x;
    dz = target[2] - camera->pos.z;
    flat = sqrtf(dx * dx + dz * dz);
    camera->yaw = atan2f(dx, -dz);
    camera->pitch = atan2f(camera->pos.y - target[1], flat);
    camera->zoom = camera->zoom_target = 0.0f;
    cl_data_audio_camera.player = -1;
    /* The free camera waits for this count to end before it follows its own place. */
    sr_data_game.death_camera_ticks = 0;
    fprintf(stderr, "SMOKE script freecam target=%f %f %f camera=%f %f %f yaw=%f pitch=%f\n", target[0], target[1], target[2], camera->pos.x,
            camera->pos.y, camera->pos.z, camera->yaw, camera->pitch);
}

static void script_gametype_task(void)
{
    sr_data_game.gametype = script_gametype;
}

/* On the main thread: put the free camera high above the local human and turn it. */
static void script_skyview_task(void)
{
    const int human_id = sr_players[cl_data_audio_camera.player >= 0 ? cl_data_audio_camera.player : 0].human_id;
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];
    const Human *human;

    if (human_id < 0)
        return;
    if (cl_data_audio_camera.player >= 0)
        script_view_player = cl_data_audio_camera.player;
    human = &sr_humans[human_id];
    camera->pos.x = human->bones[2].pos.x;
    camera->pos.y = human->bones[2].pos.y + script_cam_up;
    camera->pos.z = human->bones[2].pos.z;
    camera->yaw = script_yaw;
    camera->pitch = script_pitch;
    camera->zoom = camera->zoom_target = 0.0f;
    cl_data_audio_camera.player = -1;
    sr_data_game.death_camera_ticks = 0;
    fprintf(stderr, "SMOKE script skyview camera=%f %f %f yaw=%f pitch=%f\n", camera->pos.x, camera->pos.y, camera->pos.z, camera->yaw, camera->pitch);
}

/* On the main thread: move the free camera by one step of a fly and turn it. */
static void script_fly_task(void)
{
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];

    cl_data_audio_camera.player = -1;
    sr_data_game.death_camera_ticks = 0;
    camera->pos.x += script_fly[0];
    camera->pos.y += script_fly[1];
    camera->pos.z += script_fly[2];
    camera->yaw += script_fly_yaw;
}

/* On the main thread: one step of the orbit of the free camera around the centre of the city (the box of area 0). */
static void script_orbit_task(void)
{
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];
    float centre_x = 0.0f, centre_z = 0.0f, half_x = 1.0f, half_z = 1.0f, radius;
    float min_x = 1e30f, max_x = -1e30f, min_z = 1e30f, max_z = -1e30f;
    int b;

    /* The area box is the whole world, so the size of the city comes from the positions of its buildings. */
    for (b = 0; b < sr_data_city.num_buildings; b++) {
        const vec3 *at = (const vec3 *)((const uint8_t *)&sr_data_city.building_pos + (size_t)b * 0x9dc);

        if (at->x < min_x)
            min_x = at->x;
        if (at->x > max_x)
            max_x = at->x;
        if (at->z < min_z)
            min_z = at->z;
        if (at->z > max_z)
            max_z = at->z;
    }
    if (sr_data_city.num_buildings > 0) {
        centre_x = (min_x + max_x) * 0.5f;
        centre_z = (min_z + max_z) * 0.5f;
        half_x = (max_x - min_x) * 0.5f + 1.0f;
        half_z = (max_z - min_z) * 0.5f + 1.0f;
    }
    radius = script_orbit[0] * (half_x > half_z ? half_x : half_z);
    const float angle = 6.28318531f * (script_orbit[3] + script_orbit[4] * (float)script_orbit_frame / (float)script_orbit_frames);
    float dx, dz;

    if (script_orbit_frame == 0) {
        const int human_id = sr_players[cl_data_audio_camera.player >= 0 ? cl_data_audio_camera.player : 0].human_id;

        if (human_id >= 0)
            script_orbit_ground = sr_humans[human_id].bones[2].pos.y;
        fprintf(stderr, "SMOKE script orbit buildings=%d centre=%f %f half=%f %f radius=%f ground=%f\n", sr_data_city.num_buildings, centre_x, centre_z, half_x, half_z, radius, script_orbit_ground);
    }
    cl_data_audio_camera.player = -1;
    sr_data_game.death_camera_ticks = 0;
    camera->pos.x = centre_x + sinf(angle) * radius;
    camera->pos.z = centre_z + cosf(angle) * radius;
    camera->pos.y = script_orbit_ground + script_orbit[1];
    dx = centre_x - camera->pos.x;
    dz = centre_z - camera->pos.z;
    camera->yaw = atan2f(dx, -dz);
    camera->pitch = script_orbit[2] * 3.14159265f / 180.0f;
    camera->zoom = camera->zoom_target = 0.0f;
}

/* The place of the k-th thing of a load: rows of 8, in front of the camera, 5 units apart, and above the ground so that it falls. */
static void script_load_place(int k, vec3 *at, vec3 rot[3])
{
    const vec3 *turn = cl_data_audio_camera.rot;
    vec3 forward, side;

    showcase_flat(-turn[2].x, -turn[2].z, &forward);
    side.x = -forward.z;
    side.z = forward.x;
    at->x = cl_data_audio_camera.pos.x + forward.x * (15.0f + (float)(k / 8) * 6.0f) + side.x * ((float)(k % 8) - 3.5f) * 5.0f;
    at->y = cl_data_audio_camera.pos.y;
    at->z = cl_data_audio_camera.pos.z + forward.z * (15.0f + (float)(k / 8) * 6.0f) + side.z * ((float)(k % 8) - 3.5f) * 5.0f;
    rot[2].x = forward.x;
    rot[2].y = 0.0f;
    rot[2].z = forward.z;
    rot[1].x = 0.0f;
    rot[1].y = 1.0f;
    rot[1].z = 0.0f;
    rot[0].x = rot[1].y * rot[2].z - rot[1].z * rot[2].y;
    rot[0].y = rot[1].z * rot[2].x - rot[1].x * rot[2].z;
    rot[0].z = rot[1].x * rot[2].y - rot[1].y * rot[2].x;
}

static void script_cars_task(void)
{
    int k;

    for (k = 0; k < script_spawn_count; k++) {
        vec3 at, rot[3];

        script_load_place(k, &at, rot);
        createobject(k % 6, &at, NULL, rot, 0);
    }
}

static void script_crowd_task(void)
{
    int k;

    for (k = 0; k < script_spawn_count; k++) {
        vec3 at, rot[3];

        script_load_place(k, &at, rot);
        createhuman(&at.x, &rot[0].x, -1);
    }
}

/* On the main thread: move all the bones of the local human by script_teleport. */
static void script_teleport_task(void)
{
    const int human_id = sr_players[script_view_player >= 0 ? script_view_player : 0].human_id;
    Human *human;
    int k;

    if (human_id < 0)
        return;
    human = &sr_humans[human_id];
    for (k = 0; k < 15; k++) {
        human->bones[k].pos.x += script_teleport[0];
        human->bones[k].pos.y += script_teleport[1];
        human->bones[k].pos.z += script_teleport[2];
        human->bones[k].pos_prev.x += script_teleport[0];
        human->bones[k].pos_prev.y += script_teleport[1];
        human->bones[k].pos_prev.z += script_teleport[2];
    }
    fprintf(stderr, "SMOKE script teleport hip=%f %f %f\n", human->bones[0].pos.x, human->bones[0].pos.y, human->bones[0].pos.z);
}

static void script_aim_task(void)
{
    script_player()->move_mode = 2;
}

/* The key X works only with the debug flag, and the smoke build sets that flag with SR_DEBUGIT. The step sets it, and it holds the key X
 * through extra_key, because the keyboard of the smoke client is rebuilt every frame. */
static void script_view_task(void)
{
    if (cl_data_audio_camera.player < 0)
        cl_data_audio_camera.player = script_view_player;
    if (script_third)
        sr_data_debugit = 1;
    InterlockedExchange(&extra_key, script_third ? SCRIPT_KEY_X : 0);
}

/* On the main thread: put one more human in front of the camera, so that a capture shows a body from outside. */
static void script_spawn_task(void)
{
    const vec3 *turn = cl_data_audio_camera.rot;
    vec3 forward, at, rot[3];

    showcase_flat(-turn[2].x, -turn[2].z, &forward);
    at.x = cl_data_audio_camera.pos.x + forward.x * script_human_distance;
    at.y = cl_data_audio_camera.pos.y - script_human_down;
    at.z = cl_data_audio_camera.pos.z + forward.z * script_human_distance;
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

/* The bit mask of a list of keys such as w+space, or -1 when a name is not known. */
static int script_key_mask(const char *list)
{
    char copy[SCRIPT_LINE_SIZE], *word, *rest = NULL;
    int mask = 0;

    if (!strcmp(list, "none"))
        return 0;
    strncpy(copy, list, sizeof copy - 1);
    copy[sizeof copy - 1] = 0;
    for (word = strtok_s(copy, "+", &rest); word != NULL; word = strtok_s(NULL, "+", &rest)) {
        if (!strcmp(word, "w"))
            mask |= 1;
        else if (!strcmp(word, "a"))
            mask |= 2;
        else if (!strcmp(word, "s"))
            mask |= 4;
        else if (!strcmp(word, "d"))
            mask |= 8;
        else if (!strcmp(word, "space"))
            mask |= 16;
        else if (!strcmp(word, "1"))
            mask |= 32;
        else if (!strcmp(word, "r"))
            mask |= 64;
        else if (!strcmp(word, "shift"))
            mask |= 128;
        else
            return -1;
    }
    return mask;
}

/* Read and check the file. Return 1, or 0 with a message on stderr that names the line. */
static int script_read(const char *path)
{
    char line[SCRIPT_LINE_SIZE + 16];
    FILE *file = fopen(path, "rb");
    int number = 0;

    if (file == NULL) {
        fprintf(stderr, "SMOKE script: cannot open %s\n", path);
        return 0;
    }
    script_count = 0;
    while (fgets(line, sizeof line, file) != NULL) {
        char *text = line, *end;
        ScriptStep *step;
        int got;

        number++;
        if (strlen(line) >= SCRIPT_LINE_SIZE && line[strlen(line) - 1] != '\n') {
            fprintf(stderr, "SMOKE script: line %d is too long\n", number);
            fclose(file);
            return 0;
        }
        while (*text == ' ' || *text == '\t')
            text++;
        end = text + strlen(text);
        while (end > text && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ' || end[-1] == '\t'))
            *--end = 0;
        if (*text == 0 || *text == '#')
            continue;
        if (script_count >= SCRIPT_MAX_LINES) {
            fprintf(stderr, "SMOKE script: more than %d steps\n", SCRIPT_MAX_LINES);
            fclose(file);
            return 0;
        }
        step = &script_steps[script_count];
        memset(step, 0, sizeof *step);
        got = sscanf(text, "%15s", step->word);
        if (got != 1) {
            fclose(file);
            return 0;
        }
        text += strlen(step->word);
        while (*text == ' ' || *text == '\t')
            text++;
        if (!strcmp(step->word, "env") && strchr(text, '=') != NULL && strchr(text, '=') != text) {
            strcpy(step->text, text);
        } else if (!strcmp(step->word, "click") && *text != 0) {
            strcpy(step->text, text);
        } else if (!strcmp(step->word, "shot") && *text != 0 && strlen(text) < 40 && strpbrk(text, "/\\: ") == NULL) {
            strcpy(step->text, text);
        } else if (!strcmp(step->word, "teleport") && sscanf(text, "%f %f %f", &step->a, &step->b, &script_cam_up) == 3 &&
                   fabsf(step->a) <= 2000.0f && fabsf(step->b) <= 2000.0f && fabsf(script_cam_up) <= 2000.0f) {
            /* The third number goes in the integer field, in thousandths, as the freecam step does. */
            step->count = (int)(script_cam_up * 1000.0f);
        } else if ((!strcmp(step->word, "spawn_car") || !strcmp(step->word, "spawn_crowd")) && sscanf(text, "%d", &step->count) == 1 &&
                   step->count > 0 && step->count <= 200) {
        } else if (!strcmp(step->word, "gametype") && sscanf(text, "%d", &step->count) == 1 && step->count >= 0 && step->count <= 4) {
        } else if (!strcmp(step->word, "wait") && sscanf(text, "%d", &step->count) == 1 && step->count > 0 && step->count <= 100000) {
        } else if (!strcmp(step->word, "spawn_human") && sscanf(text, "%f %f", &step->a, &step->b) == 2 && step->a > 0.5f &&
                   step->a < 100.0f && step->b > -10.0f && step->b < 10.0f) {
        } else if (!strcmp(step->word, "look") && sscanf(text, "%f %f", &step->a, &step->b) == 2 && step->a >= -180.0f &&
                   step->a <= 180.0f && step->b >= -90.0f && step->b <= 90.0f) {
        } else if (!strcmp(step->word, "freecam") && !strncmp(text, "sky ", 4) && sscanf(text + 4, "%f %f %f", &step->a, &step->b, &step->c) == 3 &&
                   step->a >= -180.0f && step->a <= 180.0f && step->b >= -90.0f && step->b <= 90.0f && step->c >= 0.0f && step->c <= 2000.0f) {
            step->every = 1;
        } else if (!strcmp(step->word, "freecam") && !strncmp(text, "orbit ", 6) &&
                   sscanf(text + 6, "%d %f %f %f %f %f", &step->count, &step->a, &step->b, &step->c, &step->d, &step->e) == 6 && step->count > 0 &&
                   step->count <= 20000 && step->a >= 0.0f && step->a <= 1.0f && fabsf(step->b) <= 2000.0f && fabsf(step->c) <= 90.0f &&
                   step->d >= 0.0f && step->d <= 1.0f && fabsf(step->e) <= 4.0f) {
            step->every = 3;
        } else if (!strcmp(step->word, "freecam") && !strncmp(text, "fly ", 4) &&
                   sscanf(text + 4, "%f %f %f %d %f", &step->a, &step->b, &step->c, &step->count, &step->d) >= 4 && step->count > 0 && step->count <= 20000 &&
                   fabsf(step->a) <= 4000.0f && fabsf(step->b) <= 4000.0f && fabsf(step->c) <= 4000.0f && fabsf(step->d) <= 3600.0f) {
            step->every = 2;
        } else if (!strcmp(step->word, "freecam") && sscanf(text, "%f %f %f", &step->a, &step->b, &script_cam_up) == 3 &&
                   step->a >= -180.0f && step->a <= 180.0f && step->b >= 0.2f && step->b <= 20.0f && script_cam_up >= -5.0f && script_cam_up <= 5.0f) {
            step->count = (int)(script_cam_up * 1000.0f);
        } else if (!strcmp(step->word, "aim") && *text == 0) {
        } else if (!strcmp(step->word, "view") && (!strcmp(text, "first") || !strcmp(text, "third"))) {
            strcpy(step->text, text);
        } else if (!strcmp(step->word, "sweep")) {
            char name[SCRIPT_LINE_SIZE];

            if (sscanf(text, "%39s %f %d", name, &step->a, &step->count) != 3 || strpbrk(name, "/\\:") != NULL || step->a < -180.0f ||
                step->a > 180.0f || step->count < 1 || step->count > 72) {
                fprintf(stderr, "SMOKE script: line %d is not a step of the grammar\n", number);
                fclose(file);
                return 0;
            }
            strcpy(step->text, name);
        } else if (!strcmp(step->word, "turn")) {
            char ramp[16], name[SCRIPT_LINE_SIZE];
            const int got = sscanf(text, "%f %d %15s %39s %d", &step->a, &step->count, ramp, name, &step->every);

            if ((got != 3 && got != 5) || step->a < -360.0f || step->a > 360.0f || step->count < 1 || step->count > 2000 ||
                (strcmp(ramp, "snap") && strcmp(ramp, "linear") && strcmp(ramp, "smooth")) ||
                (got == 5 && (strpbrk(name, "/\\:") != NULL || step->every < 1 || step->every > step->count))) {
                fprintf(stderr, "SMOKE script: line %d is not a step of the grammar\n", number);
                fclose(file);
                return 0;
            }
            step->b = !strcmp(ramp, "snap") ? 0.0f : !strcmp(ramp, "linear") ? 1.0f : 2.0f;
            strcpy(step->text, got == 5 ? name : "");
            if (got != 5)
                step->every = 0;
        } else if (!strcmp(step->word, "keys")) {
            char names[SCRIPT_LINE_SIZE], name[SCRIPT_LINE_SIZE];
            const int got = sscanf(text, "%159s %d %39s %d", names, &step->count, name, &step->every);

            step->b = (float)script_key_mask(names);
            if ((got != 2 && got != 4) || step->b < 0.0f || step->count < 1 || step->count > 2000 ||
                (got == 4 && (strpbrk(name, "/\\:") != NULL || step->every < 1 || step->every > step->count))) {
                fprintf(stderr, "SMOKE script: line %d is not a step of the grammar\n", number);
                fclose(file);
                return 0;
            }
            strcpy(step->text, got == 4 ? name : "");
            if (got != 4)
                step->every = 0;
        } else if (!strcmp(step->word, "hold") && *text != 0 && script_key_mask(text) >= 0) {
            step->b = (float)script_key_mask(text);
        } else if (!strcmp(step->word, "mark") && *text != 0 && strlen(text) < 40 && strpbrk(text, "/\\: ") == NULL) {
            strcpy(step->text, text);
        } else if (!strcmp(step->word, "record") && (!strcmp(text, "stop") || (sscanf(text, "start %d", &step->count) == 1 && step->count >= 1 &&
                                                                               step->count <= 2000))) {
            if (!strcmp(text, "stop"))
                step->count = 0;
        } else if (!strcmp(step->word, "leave") && (*text == 0 || !strcmp(text, "editor"))) {
            strcpy(step->text, text);
        } else {
            fprintf(stderr, "SMOKE script: line %d is not a step of the grammar\n", number);
            fclose(file);
            return 0;
        }
        script_count++;
    }
    fclose(file);
    if (script_count == 0) {
        fprintf(stderr, "SMOKE script: no step in %s\n", path);
        return 0;
    }
    return 1;
}

static int script(void)
{
    const char *path = getenv("SR_SMOKE_SCRIPT");
    int i;

    if (path == NULL || !script_read(path))
        return 0;
    for (i = 0; i < script_count; i++) {
        const ScriptStep *step = &script_steps[i];

        fprintf(stderr, "SMOKE STAGE script %s %s\n", step->word, step->text);
        if (!strcmp(step->word, "env")) {
            if (_putenv(step->text) != 0)
                return 0;
        } else if (!strcmp(step->word, "click")) {
            if (!click(step->text))
                return 0;
        } else if (!strcmp(step->word, "hold")) {
            InterlockedExchange(&script_held_request, (LONG)step->b);
        } else if (!strcmp(step->word, "mark")) {
            strcpy(script_mark_name, step->text);
            script_record_count = 0;
            /* A part that starts while the record is on gets a capture at its start. */
            script_record_since = script_record_every > 0 ? script_record_every : 0;
            if (script_record_every > 0 && !script_tick())
                return 0;
        } else if (!strcmp(step->word, "record")) {
            script_record_every = step->count;
            /* The start point takes a capture at once. */
            script_record_since = script_record_every;
            if (script_record_every > 0 && !script_tick())
                return 0;
        } else if (!strcmp(step->word, "wait")) {
            if (script_record_every > 0) {
                int n;

                /* One frame at a time, so the record can take its captures in the wait. */
                for (n = 0; n < step->count; n++)
                    if (!wait_screen(game_screen, 1, 0, STEP_MS, "script wait") || !script_tick())
                        return 0;
            } else if (!wait_screen(game_screen, (unsigned)step->count, 0, STEP_MS, "script wait")) {
                return 0;
            }
        } else if (!strcmp(step->word, "spawn_human")) {
            script_human_distance = step->a;
            script_human_down = step->b;
            if (!run_on_main(script_spawn_task))
                return 0;
        } else if (!strcmp(step->word, "look")) {
            script_yaw = step->a * 3.14159265f / 180.0f;
            script_pitch = step->b * 3.14159265f / 180.0f;
            if (!run_on_main(script_look_task))
                return 0;
        } else if (!strcmp(step->word, "spawn_car") || !strcmp(step->word, "spawn_crowd")) {
            script_spawn_count = step->count;
            if (!run_on_main(!strcmp(step->word, "spawn_car") ? script_cars_task : script_crowd_task))
                return 0;
        } else if (!strcmp(step->word, "gametype")) {
            script_gametype = step->count;
            if (!run_on_main(script_gametype_task))
                return 0;
        } else if (!strcmp(step->word, "teleport")) {
            script_teleport[0] = step->a;
            script_teleport[1] = step->b;
            script_teleport[2] = (float)step->count / 1000.0f;
            if (!run_on_main(script_teleport_task))
                return 0;
        } else if (!strcmp(step->word, "freecam") && step->every == 1) {
            script_yaw = step->a * 3.14159265f / 180.0f;
            script_pitch = step->b * 3.14159265f / 180.0f;
            script_cam_up = step->c;
            script_cam_follow = 0;
            if (!run_on_main(script_skyview_task))
                return 0;
        } else if (!strcmp(step->word, "freecam") && step->every == 3) {
            int n;

            script_cam_follow = 0;
            script_orbit[0] = step->a;
            script_orbit[1] = step->b;
            script_orbit[2] = step->c;
            script_orbit[3] = step->d;
            script_orbit[4] = step->e;
            script_orbit_frames = step->count;
            for (n = 0; n < step->count; n++) {
                script_orbit_frame = n;
                if (!run_on_main(script_orbit_task) || !wait_screen(game_screen, 1, 0, STEP_MS, "script orbit") || !script_tick())
                    return 0;
            }
        } else if (!strcmp(step->word, "freecam") && step->every == 2) {
            int n;

            script_cam_follow = 0;
            script_fly[0] = step->a / (float)step->count;
            script_fly[1] = step->b / (float)step->count;
            script_fly[2] = step->c / (float)step->count;
            script_fly_yaw = step->d * 3.14159265f / 180.0f / (float)step->count;
            for (n = 0; n < step->count; n++)
                if (!run_on_main(script_fly_task) || !wait_screen(game_screen, 1, 0, STEP_MS, "script fly") || !script_tick())
                    return 0;
        } else if (!strcmp(step->word, "freecam")) {
            script_cam_angle = step->a * 3.14159265f / 180.0f;
            script_cam_dist = step->b;
            script_cam_up = (float)step->count / 1000.0f;
            script_cam_follow = 1;
            if (!run_on_main(script_freecam_task))
                return 0;
        } else if (!strcmp(step->word, "aim")) {
            if (!run_on_main(script_aim_task))
                return 0;
        } else if (!strcmp(step->word, "view")) {
            script_third = !strcmp(step->text, "third");
            script_cam_follow = 0;
            if (!run_on_main(script_view_task))
                return 0;
        } else if (!strcmp(step->word, "sweep")) {
            int n;

            for (n = 0; n < step->count; n++) {
                char name[SCRIPT_LINE_SIZE + 8];

                if (n > 0) {
                    script_turn = step->a * 3.14159265f / 180.0f;
                    if (!run_on_main(script_turn_task))
                        return 0;
                }
                if (!wait_screen(game_screen, 30, 0, STEP_MS, "script sweep"))
                    return 0;
                snprintf(name, sizeof name, "%s_%d", step->text, n);
                if (!shot(name))
                    return 0;
            }
        } else if (!strcmp(step->word, "turn")) {
            float done = 0.0f;
            int n, taken = 0;
            char name[SCRIPT_LINE_SIZE + 8];

            if (step->every > 0) {
                snprintf(name, sizeof name, "%s_%d", step->text, taken++);
                if (!shot(name))
                    return 0;
            }
            for (n = 1; n <= step->count; n++) {
                const float t = (float)n / (float)step->count;
                const float eased = step->b == 0.0f ? 1.0f : step->b == 1.0f ? t : t * t * (3.0f - 2.0f * t);

                script_turn = (eased - done) * step->a * 3.14159265f / 180.0f;
                done = eased;
                if (!run_on_main(script_turn_task) || !wait_screen(game_screen, 1, 0, STEP_MS, "script turn") || !script_tick())
                    return 0;
                if (step->every > 0 && n % step->every == 0) {
                    snprintf(name, sizeof name, "%s_%d", step->text, taken++);
                    if (!shot(name))
                        return 0;
                }
            }
        } else if (!strcmp(step->word, "keys")) {
            int n, taken = 0;
            char name[SCRIPT_LINE_SIZE + 8];

            InterlockedExchange(&script_held_request, (LONG)step->b);
            for (n = 0; n <= step->count; n++) {
                if (n > 0 && (script_cam_follow ? !run_on_main(script_freecam_task) : 0))
                    return 0;
                if (step->every > 0 && n % step->every == 0) {
                    snprintf(name, sizeof name, "%s_%d", step->text, taken++);
                    if (!shot(name)) {
                        InterlockedExchange(&script_held_request, 0);
                        return 0;
                    }
                }
                if (n < step->count && (!wait_screen(game_screen, 1, 0, STEP_MS, "script keys") || !script_tick())) {
                    InterlockedExchange(&script_held_request, 0);
                    return 0;
                }
            }
            InterlockedExchange(&script_held_request, 0);
        } else if (!strcmp(step->word, "shot")) {
            if (!shot(step->text))
                return 0;
        } else if (!strcmp(step->word, "leave")) {
            if (!strcmp(step->text, "editor")) {
                if (!leave_game(list_screen) || !click("Exit") || !wait_screen(main_screen, INPUT_FRAMES, 0, STEP_MS, "back to main"))
                    return 0;
            } else if (!leave_game(main_screen)) {
                return 0;
            }
        }
    }
    return 1;
}
