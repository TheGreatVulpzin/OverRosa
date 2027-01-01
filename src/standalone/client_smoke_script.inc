/* The scenario "script": the steps come from a text file (SR_SMOKE_SCRIPT), so a new capture needs no new build of the client. The grammar is
 * checked before the first step runs, and tools/smoke_script.py checks the same grammar for the files of tools/smoke.
 *
 *   # comment                   a line that starts with # or is empty does nothing
 *   env NAME=VALUE              set an environment variable of the process (for example SR_SKIN_BODY=ds)
 *   click TEXT                  click the menu item with this text
 *   wait FRAMES                 wait until the game screen shows, then for this many frames (use it after "click Demo")
 *   variants INDEX BODY TEXT    give the human INDEX a body with a choice of variants, for example "variants 5 1 clothes=none hair=short". The host does
 *                               the same: it turns the names into the mask of the parts
 *   appearance INDEX BODY [SKIN [SCALE]]
 *                               set the appearance of the human INDEX (body number from 1, 0 is the default body, 255 the model of the game), as a packet 0x70 of a server does
 *   spawn_human DISTANCE DOWN   one more human, DISTANCE units in front of the camera and DOWN units under it, facing the camera
 *   shot NAME                   take a capture
 *   spawn_car N [FIRST COUNT [DRIVERS]]
 *                               N vehicles in rows in front of the camera, for a scene with more load. The kinds are FIRST to FIRST + COUNT - 1 in turn
 *                               (0 to 5 cars, 6 beamer, 7 van, 8 minivan, 9 truck, 10 trailer, 11 helicopter, 12 train; the default is 0 and 6). With DRIVERS at 1
 *                               a human with no player sits in the driver seat of each car, van and truck.
 *   spawn_crowd N               N humans with no player in rows in front of the camera, for a scene with more load
 *   cruise FRAMES SPEED UP PITCH
 *                               fly the free camera straight ahead for FRAMES frames, SPEED units a frame, UP units above the local human, looking PITCH degrees
 *                               down. The first cruise of a script starts behind the local human, and the next ones go on from where the camera is. The
 *                               things that spawn_car and spawn_crowd put in front of the camera are then in the picture, and the camera passes by them.
 *   cleanup                     remove every vehicle and every human but the local one, so the next part starts from a clean world.
 *   wreck EVERY                 every EVERY-th vehicle breaks by itself: all its windows turn into glass, its tires go flat and its panels fall off
 *   explode YANK UP             every vehicle blows up: each part of it flies away from the middle of the vehicle at a speed up to YANK and UP upward (0 to 1),
 *                               its windows break, its tires go flat, its panels fall off, and its health is 0
 *   buy MENU CHOICE             press a choice of a menu of the local player, as a click does: MENU is 3 (buy), 4 (weapons), 5 (ammo), 6 (vehicles) or 7
 *                               (equipment), CHOICE the number of the button. It takes three frames.
 *   blast YANK UP               one hard pull, in one frame: every car and every human but the local one gets a speed of YANK (0 to 1) toward a point above
 *                               the rows of a load (the singularity) and UP (0 to 1) upward, each with a little spread so the load breaks apart. The humans go
 *                               limp (ragdoll) and every window of every car breaks into glass. A speed is in units a tick: 0.3 up throws a body about 16 units high.
 *   chaos FRAMES PULL LIFT SWIRL [RADIUS HEIGHT TURNS]
 *                               for FRAMES frames, move the same things: each frame adds PULL (0 to 0.05) toward the singularity, LIFT (0 to 0.05) upward and
 *                               SWIRL (0 to 0.05) around it, and the humans stay limp. With RADIUS, HEIGHT and TURNS the free camera flies through it: it
 *                               circles the singularity TURNS times, passes close to the middle (RADIUS is the widest distance), and rises and falls up to HEIGHT
 *                               units, always looking at the singularity. It makes a load that moves, so the solver has real work, with contacts that change.
 *                               Use both after spawn_car and spawn_crowd.
 *   teleport DX DY DZ           move the local human by DX DY DZ (world axes, in units) from where it is now. Every bone moves by the same
 *                               amount and keeps its speed, so the body is whole at the new place. Use a wait after it so the body settles.
 *   list_players N              add N players with no human (1 to 200) to the teams of a round, to look at the player list
 *   gametype N                  set the game mode (0 and 2 are the demos, 3 the round, 4 the world) before the host screen starts the game. Use it
 *                               between "click Host" and the last "click Start"
 *   sun DEG                     set the angle of the sun from straight up, 0 to 360 degrees (80 is the evening, 180 midnight, 280 the morning), while the game runs
 *   timelapse FROM TO COUNT    move the sun from one tilt to the other in COUNT frames (0 to 720 degrees, so a night can cross 360)
 *   meteor                      start a shooting star in the middle of the view (at night)
 *   year PART                   the part of the year for the stars: 0 is January, 0.5 is July
 *   moon PART                   set the phase of the moon, 0 to 1 (0 is the new moon, 0.25 the first quarter, 0.5 the full moon)
 *   shadows MODELS BUILDINGS INTERIORS
 *                               set the three shadow buttons of the options (1 on, 0 off) while the game runs
 *   look YAW PITCH              turn the view of the local player, in degrees (yaw -180 to 180, pitch -90 to 90, a negative pitch looks up)
 *   help on|off                 show the help lines of F1, or hide them
 *   wheel <n>                   turn the mouse wheel, up for a number over 0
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
 *   give MOD:NAME HAND          put a new item of a mod in a hand of the local human: HAND is 0 (right) or 1 (left). The items that the hand holds go away
 *   place MOD:NAME AHEAD RIGHT UP TURN
 *                               put a new object of a mod (a vehicle or a prop), or a vehicle of the game (overrosa:town), on the ground, AHEAD units
 *                               in front of the local human, RIGHT units to its right and UP units over the ground, turned by TURN degrees. With 0 its
 *                               front is to the human
 *   destroy                     take all the health of the thing of the last "place", as a shot does. A prop with destroy_action then runs it
 *   effect MOD:NAME AHEAD RIGHT UP
 *                               play an effect at a place, as "place" gives it. The place is UP units over the ground
 *   glass                       write in the log how many windows of the buildings and of the vehicles are whole, how many of the buildings are near the
 *                               local human, and where the nearest one is
 *   heard MOD:NAME              fail when this sound of a mod did not play since the last heard step of the same sound (or the start)
 *   keys KEYS FRAMES [NAME EVERY]
 *                               hold keys for FRAMES frames. KEYS is w, a, s, d, space, 1 (first team), r (spawn, and reload with an item in the hand), shift
 *                               (run, and the other hand), e (use), h (the players of a round), j (the list of the statuses), c (the map), tab (the menu
 *                               of a shop or a base), pageup and pagedown (the pages of a list) and fire (the left mouse button) joined with +, or none. With NAME and EVERY, take a
 *                               capture named NAME_0, NAME_1, and so on, at the start and after every EVERY frames. If a freecam step came
 *                               before, the free camera follows the player in each frame, so a walk and a jump stay in the picture.
 *   hold KEYS                   hold the keys from now on, until the next hold. It does not wait, so a turn or a wait that follows runs with the
 *                               keys down (walk and turn together). hold none lets go of them.
 *   motion NAME                 write the highest speeds since the last motion step (or the start) in the log: of the bones, the items, the particles of
 *                               the vehicles and the bullets, in units a tick. It also writes how far the local human got from its place, its lowest
 *                               height, and the number of things whose place or speed is not a finite number. The step fails when there is one
 *   mark NAME                   start a part of the script with this name, as a marker on a timeline. The captures of record are named NAME_0,
 *                               NAME_1, and so on, so tools/make_storyboard.py --parts finds each part by its name and writes it on the picture
 *   record start EVERY          from now on, take a capture every EVERY frames, in every step that waits (wait, turn, keys), with a capture at
 *                               this point. record stop ends it. A script can have several starts and stops, and the frames between a stop and
 *                               the next start are not captured. A mark while the record is on also takes a capture, at the start of the part.
 *   sweep NAME STEP COUNT       COUNT captures named NAME_0, NAME_1, and so on. Before each one after the first, turn the player STEP degrees
 *   menu_wait FRAMES            wait in a menu, where the step wait has no game to look at
 *   phase N                     change the phase of the game on this client: 1 the lobby, 2 the round, 3 the end of the round. For the music
 *   leave                       leave the game for the main menu
 *   leave editor                leave a building of the editor (click Editor, click a building) for the list and then for the main menu
 */
int createhuman(float *pos, float *rot, int player);
void deletehuman(uint32_t human);
void deleteobject(int object);
int linkitem(uint32_t item, uint32_t child, int human, int slot);
void deleteitem(int item);
int createobject(int type, const vec3 *pos, const vec3 *vel, const vec3 rot[3], int color);

enum { SCRIPT_MAX_LINES = 256, SCRIPT_LINE_SIZE = 160 };

typedef struct ScriptStep {
    char word[16];
    char text[SCRIPT_LINE_SIZE];
    float a, b, c, d, e, f;
    int count;
    int every;
} ScriptStep;

static ScriptStep script_steps[SCRIPT_MAX_LINES];
static int script_count;
static float script_human_distance, script_human_down;
static float script_teleport[3];
static int script_spawn_count, script_gametype, script_list_players;
static float script_yaw, script_pitch, script_turn;
static int script_third, script_view_player;
extern double cl_sun_tilt_test, cl_moon_phase_test, cl_year_test;
extern int cl_meteor_test;
extern int cl_shadow_models, cl_shadow_buildings, cl_shadow_interiors;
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

/* On the main thread: players for the list of a round, with no human. They get a team each in turn. */
static void script_crowd_list_task(void)
{
    int i, left = script_list_players;

    for (i = 255; i > 0 && left > 0; i--)
        if (!sr_players[i].active) {
            memset(&sr_players[i], 0, sizeof(Player));
            sr_players[i].active = 1;
            sr_players[i].human_id = -1;
            sr_players[i].team = left % 3;
            sr_players[i].money = left * 10;
            snprintf(sr_players[i].name, sizeof sr_players[i].name, "Player %d", left--);
        }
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

/* The game has 16384 bonds and 16384 particles. A vehicle costs about 100 bonds and a human about 30. Past the limit createbond writes outside the table and the
 * game crashes, so a spawn step stops at this number and says so. */
#define SCRIPT_BOND_LIMIT 14500

static int script_spawn_first, script_spawn_kinds, script_spawn_drivers;

static void script_cars_task(void)
{
    int k;

    for (k = 0; k < script_spawn_count; k++) {
        vec3 at, rot[3];
        const int kind = script_spawn_first + k % script_spawn_kinds;
        int object;

        if (sr_numofbonds > SCRIPT_BOND_LIMIT) {
            fprintf(stderr, "SMOKE script spawn_car stopped at %d of %d: %d bonds\n", k, script_spawn_count, sr_numofbonds);
            return;
        }

        script_load_place(k, &at, rot);
        object = createobject(kind, &at, NULL, rot, 0);
        if (script_spawn_drivers && object >= 0 && kind <= 10 && kind != 10) {
            /* A human with no player at the place of the driver, and the seat marked as taken. humansimulation then holds it in the seat. */
            const int human = createhuman(&at.x, &rot[0].x, -1);

            if (human >= 0) {
                sr_humans[human].vehicle_id = object;
                sr_humans[human].vehicle_seat = 0;
                sr_objects[object].driver = human;
            }
        }
    }
}

static void script_crowd_task(void)
{
    int k;

    for (k = 0; k < script_spawn_count; k++) {
        vec3 at, rot[3];

        if (sr_numofbonds > SCRIPT_BOND_LIMIT) {
            fprintf(stderr, "SMOKE script spawn_crowd stopped at %d of %d: %d bonds\n", k, script_spawn_count, sr_numofbonds);
            return;
        }
        script_load_place(k, &at, rot);
        createhuman(&at.x, &rot[0].x, -1);
    }
}

/* The "blast" and "chaos" steps. The singularity is above the middle of the rows of a load. Every car particle and every bone of a human gets a
 * push toward it, upward and around it. The speed is capped, so the load stays in the scene and does not fly away. */
extern volatile int frame_log_phase; /* setup/frame_log.h: the part of the script, written in the frame log */
static float script_chaos[3];
static float script_chaos_camera[3]; /* radius, height, turns: radius 0 leaves the camera alone */
static int script_chaos_frame, script_chaos_frames;
static float script_chaos_turn0, script_chaos_turn_end; /* the turn of the camera goes on from one chaos step to the next */
static int script_chaos_camera_on;
static float script_blast[2];
static int script_parse_got; /* the number of values that the parser read in a step with optional values */
static vec3 script_chaos_point;
static int script_chaos_point_set;

void __cdecl createwindowsprites(int object, int face, const vec3 *hit, const vec3 *impulse);

/* The singularity is in front of the camera, in the middle of what it looks at, so the yank and the fall are in the picture and not only in the sound.
 * The rows of a load start 15 units in front of the camera, so the point is a little behind the far rows, and a little above the middle of the view. */
static void script_chaos_find_point(void)
{
    const vec3 *turn = cl_data_audio_camera.rot;

    if (script_chaos_point_set || script_chaos_camera_on)
        return;
    script_chaos_point.x = cl_data_audio_camera.pos.x - turn[2].x * 26.0f;
    script_chaos_point.y = cl_data_audio_camera.pos.y - turn[2].y * 26.0f + 3.0f;
    script_chaos_point.z = cl_data_audio_camera.pos.z - turn[2].z * 26.0f;
    script_chaos_point_set = 1;
    fprintf(stderr, "SMOKE script chaos point=%f %f %f\n", script_chaos_point.x, script_chaos_point.y, script_chaos_point.z);
}

static void script_chaos_push(vec3 *vel, const vec3 *pos)
{
    float dx = script_chaos_point.x - pos->x, dy = script_chaos_point.y - pos->y, dz = script_chaos_point.z - pos->z;
    float length = sqrtf(dx * dx + dy * dy + dz * dz), speed;

    if (length < 1.0f)
        length = 1.0f;
    dx /= length;
    dy /= length;
    dz /= length;
    vel->x += dx * script_chaos[0] - dz * script_chaos[2];
    vel->y += dy * script_chaos[0] + script_chaos[1];
    vel->z += dz * script_chaos[0] + dx * script_chaos[2];
    speed = sqrtf(vel->x * vel->x + vel->y * vel->y + vel->z * vel->z);
    if (speed > 1.0f) {
        vel->x /= speed;
        vel->y /= speed;
        vel->z /= speed;
    }
}

/* A spread from 0 to 1 that depends only on the number of the thing, so two runs of a script are the same. */
static float script_spread(int number)
{
    unsigned word = (unsigned)number * 2654435761u + 12345u;

    word ^= word >> 15;
    word *= 2246822519u;
    word ^= word >> 13;
    return (float)(word & 0xffffu) / 65535.0f;
}

/* One hard pull. Every window of a car breaks into glass. */
static void script_blast_push(vec3 *vel, const vec3 *pos, int number)
{
    const float dx = script_chaos_point.x - pos->x, dz = script_chaos_point.z - pos->z;
    float length = sqrtf(dx * dx + dz * dz);

    if (length < 1.0f)
        length = 1.0f;
    vel->x = dx / length * script_blast[0] * (0.5f + script_spread(number));
    vel->z = dz / length * script_blast[0] * (0.5f + script_spread(number + 7919));
    vel->y = script_blast[1] * (0.5f + script_spread(number + 104729));
}

static void script_blast_task(void)
{
    const int local = sr_players[cl_data_audio_camera.player >= 0 ? cl_data_audio_camera.player : 0].human_id;
    int i, j, face, broken = 0;

    script_chaos_find_point();
    for (i = 0; i < SR_HUMAN_CAPACITY; i++) {
        Human *human = &sr_humans[i];

        if (!human->active || i == local)
            continue;
        human->stun_timer = 600;
        for (j = 0; j < 15; j++)
            script_blast_push(&human->bones[j].vel, &human->bones[j].pos, i * 16 + j);
    }
    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        Object *object = &sr_objects[i];
        vec3 impulse;

        if (!object->active)
            continue;
        for (j = 0; j < object->num_particles; j++)
            script_blast_push(&sr_particles[object->particles[j]].vel, &sr_particles[object->particles[j]].pos, 4000 + i * 64 + j);
        impulse.x = (script_chaos_point.x - object->pos.x) * 0.002f;
        impulse.y = script_blast[1] * 0.2f;
        impulse.z = (script_chaos_point.z - object->pos.z) * 0.002f;
        for (face = 0; face < object->num_faces && face < 272; face++) {
            if (object->faces[face].is_window && object->faces[face].health > 0) {
                object->faces[face].health = 0;
                if (object->type < 10)
                    createwindowsprites(i, face, &object->pos, &impulse);
                broken++;
            }
        }
    }
    fprintf(stderr, "SMOKE script blast windows=%d\n", broken);
}

/* One frame of the free camera of the "chaos" step: it circles the singularity, goes close to the middle twice in a turn, and rises and falls. */
static void script_chaos_camera_task(void)
{
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];
    const float turn = script_chaos_turn0 + 6.2831853f * script_chaos_camera[2] * (float)script_chaos_frame / (float)script_chaos_frames;
    const float radius = script_chaos_camera[0] * (0.45f + 0.55f * (0.5f + 0.5f * cosf(turn * 2.0f)));
    const float height = script_chaos_camera[1] * (0.5f + 0.5f * sinf(turn * 3.0f));
    float dx, dz;

    cl_data_audio_camera.player = -1;
    sr_data_game.death_camera_ticks = 0;
    camera->pos.x = script_chaos_point.x + sinf(turn) * radius;
    camera->pos.z = script_chaos_point.z + cosf(turn) * radius;
    camera->pos.y = script_chaos_point.y - 4.0f + height;
    dx = script_chaos_point.x - camera->pos.x;
    dz = script_chaos_point.z - camera->pos.z;
    camera->yaw = atan2f(dx, -dz);
    camera->pitch = atan2f(camera->pos.y - script_chaos_point.y, sqrtf(dx * dx + dz * dz) + 0.01f);
    camera->zoom = camera->zoom_target = 0.0f;
}

/* A camera that changes mode does not cut: it slides from where it was to where the new mode puts it, in SCRIPT_BLEND frames, with a smooth start and end.
 * script_camera_capture keeps the pose, and script_camera_blend mixes it into the pose that a mode just wrote. */
#define SCRIPT_BLEND 25
static float script_blend_from[5]; /* x, y, z, yaw, pitch */
static int script_blend_left;

static void script_camera_capture(void)
{
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];

    script_blend_from[0] = cl_data_audio_camera.pos.x;
    script_blend_from[1] = cl_data_audio_camera.pos.y;
    script_blend_from[2] = cl_data_audio_camera.pos.z;
    script_blend_from[3] = camera->yaw;
    script_blend_from[4] = camera->pitch;
    script_blend_left = SCRIPT_BLEND;
}

static void script_camera_blend(InputCamera *camera)
{
    float k, turn;

    if (script_blend_left <= 0)
        return;
    k = 1.0f - (float)script_blend_left / (float)SCRIPT_BLEND;
    k = k * k * (3.0f - 2.0f * k);
    camera->pos.x = script_blend_from[0] + (camera->pos.x - script_blend_from[0]) * k;
    camera->pos.y = script_blend_from[1] + (camera->pos.y - script_blend_from[1]) * k;
    camera->pos.z = script_blend_from[2] + (camera->pos.z - script_blend_from[2]) * k;
    turn = camera->yaw - script_blend_from[3];
    while (turn > 3.14159265f)
        turn -= 6.2831853f;
    while (turn < -3.14159265f)
        turn += 6.2831853f;
    camera->yaw = script_blend_from[3] + turn * k;
    camera->pitch = script_blend_from[4] + (camera->pitch - script_blend_from[4]) * k;
    script_blend_left--;
}

static float script_cruise[3]; /* speed, up, pitch in radians */
static float script_cruise_pos[2], script_cruise_yaw; /* where the cruise is: the camera shows it through the blend */
static int script_cruise_started;

/* One frame of the "cruise" step: the free camera moves along the way it looks. The first frame is a cut, with no slide: the scene goes from the view
 * of the player to a view over the city. */
static void script_cruise_task(void)
{
    InputCamera *camera = &((InputCamera *)sr_data_camera)[0];
    const int human_id = sr_players[script_view_player >= 0 ? script_view_player : 0].human_id;

    if (!script_cruise_started) {
        const vec3 *turn = cl_data_audio_camera.rot;
        vec3 forward;

        showcase_flat(-turn[2].x, -turn[2].z, &forward);
        if (human_id >= 0) {
            script_cruise_pos[0] = sr_humans[human_id].bones[0].pos.x - forward.x * 6.0f;
            script_cruise_pos[1] = sr_humans[human_id].bones[0].pos.z - forward.z * 6.0f;
            script_orbit_ground = sr_humans[human_id].bones[0].pos.y;
        }
        script_cruise_yaw = atan2f(forward.x, -forward.z);
        script_cruise_started = 1;
    }
    cl_data_audio_camera.player = -1;
    sr_data_game.death_camera_ticks = 0;
    script_cruise_pos[0] += sinf(script_cruise_yaw) * script_cruise[0];
    script_cruise_pos[1] -= cosf(script_cruise_yaw) * script_cruise[0];
    camera->pos.x = script_cruise_pos[0];
    camera->pos.z = script_cruise_pos[1];
    camera->pos.y = script_orbit_ground + script_cruise[1];
    camera->yaw = script_cruise_yaw;
    camera->pitch = script_cruise[2];
    camera->zoom = camera->zoom_target = 0.0f;
    script_camera_blend(camera);
}

/* Break a vehicle: its windows turn into glass, its tires go flat, and (with panels) its panels fall off. */
static void script_wreck_object(int i, int panels, const vec3 *impulse)
{
    Object *object = &sr_objects[i];
    const ObjectType *type = &sr_data_objecttype[object->type];
    int face, wheel;

    for (face = 0; face < object->num_faces && face < 272; face++) {
        if (object->faces[face].is_window && object->faces[face].health > 0) {
            object->faces[face].health = 0;
            /* The trailer, the helicopter and the train have no modeled windows, and the glass code reads the model of the window. */
            if (object->type < 10)
                createwindowsprites(i, face, &object->pos, impulse);
        } else if (panels) {
            object->faces[face].health = 0;
        }
    }
    for (wheel = 0; wheel < type->num_wheels && wheel < 8; wheel++) {
        object->wheels[wheel].deflated = 1;
        object->wheels[wheel].radius *= 0.7f;
    }
}

static int script_wreck_every;
static float script_explode[2];

static void script_wreck_task(void)
{
    int i, seen = 0, broken = 0;
    const vec3 none = { 0.0f, 0.05f, 0.0f };

    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        if (!sr_objects[i].active)
            continue;
        if (seen++ % script_wreck_every == 0) {
            script_wreck_object(i, 1, &none);
            broken++;
        }
    }
    fprintf(stderr, "SMOKE script wreck vehicles=%d\n", broken);
}

static void script_explode_task(void)
{
    int i, j, blown = 0;

    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        Object *object = &sr_objects[i];
        vec3 impulse = { 0.0f, 0.1f, 0.0f };

        if (!object->active)
            continue;
        for (j = 0; j < object->num_particles; j++) {
            Particle *particle = &sr_particles[object->particles[j]];
            float dx = particle->pos.x - object->pos.x, dz = particle->pos.z - object->pos.z;
            float length = sqrtf(dx * dx + dz * dz);

            if (length < 0.2f) {
                dx = script_spread(i * 64 + j) - 0.5f;
                dz = script_spread(i * 64 + j + 3331) - 0.5f;
                length = sqrtf(dx * dx + dz * dz) + 0.01f;
            }
            particle->vel.x = dx / length * script_explode[0] * (0.5f + script_spread(i * 64 + j + 11));
            particle->vel.z = dz / length * script_explode[0] * (0.5f + script_spread(i * 64 + j + 22));
            particle->vel.y = script_explode[1] * (0.5f + script_spread(i * 64 + j + 33));
        }
        script_wreck_object(i, 1, &impulse);
        object->health = 0;
        blown++;
    }
    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        if (sr_humans[i].active && sr_humans[i].vehicle_id >= 0)
            sr_humans[i].stun_timer = 600;
    fprintf(stderr, "SMOKE script explode vehicles=%d\n", blown);
}

static int script_buy_menu, script_buy_choice, script_buy_phase;

static void script_buy_task(void)
{
    Player *player = &sr_players[cl_data_audio_camera.player >= 0 ? cl_data_audio_camera.player : 0];

    if (script_buy_phase == 0)
        player->menu = script_buy_menu;
    else if (script_buy_phase == 1)
        player->menu_action = script_buy_choice;
    fprintf(stderr, "SMOKE script buy phase=%d menu=%d money=%d\n", script_buy_phase, player->menu, player->money);
}

/* Remove every vehicle and every human but the local one, so the next part of a script starts from a clean world. The humans go first, because a human
 * in a seat points at its vehicle. The glass and the other free particles die by themselves. */
static void script_cleanup_task(void)
{
    const int local = sr_players[script_view_player >= 0 ? script_view_player : 0].human_id;
    int i, humans = 0, objects = 0;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++) {
        if (!sr_humans[i].active || i == local)
            continue;
        deletehuman((uint32_t)i);
        humans++;
    }
    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        if (!sr_objects[i].active)
            continue;
        deleteobject(i);
        objects++;
    }
    script_cruise_started = 0; /* the next cruise cuts to a new place */
    fprintf(stderr, "SMOKE script cleanup humans=%d vehicles=%d bonds=%d\n", humans, objects, sr_numofbonds);
}

static void script_chaos_task(void)
{
    const int local = sr_players[cl_data_audio_camera.player >= 0 ? cl_data_audio_camera.player : 0].human_id;
    int i, j;

    script_chaos_find_point();
    for (i = 0; i < SR_HUMAN_CAPACITY; i++) {
        Human *human = &sr_humans[i];

        if (!human->active || i == local)
            continue;
        human->stun_timer = 600;
        for (j = 0; j < 15; j++)
            script_chaos_push(&human->bones[j].vel, &human->bones[j].pos);
    }
    for (i = 0; i < SR_OBJECT_CAPACITY; i++) {
        Object *object = &sr_objects[i];

        if (!object->active)
            continue;
        for (j = 0; j < object->num_particles; j++) {
            Particle *particle = &sr_particles[object->particles[j]];

            script_chaos_push(&particle->vel, &particle->pos);
        }
    }
    if (script_chaos_camera[0] > 0.0f)
        script_chaos_camera_task();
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

static int script_wheel, script_help;

/* On the main thread: the mouse wheel, up for a number over 0. */
static void script_wheel_task(void)
{
    if (script_wheel > 0)
        cl_data_input_mouse.wheel_up += script_wheel;
    else
        cl_data_input_mouse.wheel_down -= script_wheel;
}

static void script_help_task(void)
{
    sr_data_option.help = script_help;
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
    fprintf(stderr, "SMOKE HUMAN spawned index=%d\n", createhuman(&at.x, &rot[0].x, 1));
}

/* The sounds that play now. The swap calls this in each frame, so a short sound between two steps is not lost. */
static uint8_t script_heard[SR_SOUND_BUFFERS];

static void script_sounds_sample(void)
{
    int i;

    for (i = 0; i < cl_data_audio_sound_count; i++)
        if ((unsigned)cl_data_audio_sounds[i].buffer < SR_SOUND_BUFFERS)
            script_heard[cl_data_audio_sounds[i].buffer] = 1;
}

/* What the motion step writes. The swap calls script_motion_sample in each frame. */
typedef struct ScriptMotion {
    float bone, item, particle, bullet;
    float far_away, low;
    int broken, started;
    vec3 start;
} ScriptMotion;

static ScriptMotion script_motion;

static void script_motion_of(const vec3 *pos, const vec3 *vel, float *most)
{
    const float speed = sqrtf(vel->x * vel->x + vel->y * vel->y + vel->z * vel->z);

    if (!isfinite(pos->x + pos->y + pos->z) || !isfinite(speed))
        script_motion.broken++;
    else if (speed > *most)
        *most = speed;
}

static void script_motion_sample(void)
{
    const int human = script_player()->human_id;
    int i, k;

    for (i = 0; i < SR_HUMAN_CAPACITY; i++)
        for (k = 0; sr_humans[i].active != 0 && k < 16; k++)
            script_motion_of(&sr_humans[i].bones[k].pos, &sr_humans[i].bones[k].vel, &script_motion.bone);
    for (i = 0; i < SR_ITEM_CAPACITY; i++)
        if (sr_items[i].active != 0)
            script_motion_of(&sr_items[i].pos, &sr_items[i].vel, &script_motion.item);
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        for (k = 0; sr_objects[i].active != 0 && k < sr_objects[i].num_particles; k++)
            script_motion_of(&sr_particles[sr_objects[i].particles[k]].pos, &sr_particles[sr_objects[i].particles[k]].vel, &script_motion.particle);
    for (i = 0; i < sr_numofbullets; i++)
        script_motion_of(&sr_bullets[i].pos, &sr_bullets[i].vel, &script_motion.bullet);
    if (human >= 0) {
        const vec3 at = sr_humans[human].bones[0].pos;
        float x, z, distance;

        if (!script_motion.started) {
            script_motion.started = 1;
            script_motion.start = at;
            script_motion.low = at.y;
        }
        x = at.x - script_motion.start.x;
        z = at.z - script_motion.start.z;
        distance = sqrtf(x * x + z * z);
        if (distance > script_motion.far_away)
            script_motion.far_away = distance;
        if (at.y < script_motion.low)
            script_motion.low = at.y;
    }
}

static const char *script_key;
static int script_hand, script_result;

static void script_motion_task(void)
{
    const ScriptMotion *m = &script_motion;

    fprintf(stderr, "SMOKE script motion %s bone=%g item=%g vehicle=%g bullet=%g far=%g low=%g start=%g broken=%d\n", script_key, m->bone, m->item,
            m->particle, m->bullet, m->far_away, m->low, m->start.y, m->broken);
    script_result = m->broken == 0;
    memset(&script_motion, 0, sizeof script_motion);
}

static int script_phase;
static void script_phase_task(void)
{
    sr_data_game.state = script_phase;
}

/* On the main thread: was the sound script_key heard? */
static void script_heard_task(void)
{
    const int sound = asset_registry_find_key(asset_core_registry(ASSET_KIND_SOUND), script_key);

    script_result = sound >= 0 && script_heard[sound];
    fprintf(stderr, "SMOKE script heard %s number=%d %s\n", script_key, sound, script_result ? "yes" : "no");
    if (sound >= 0)
        script_heard[sound] = 0;
}

/* On the main thread: put a new item of a mod in a hand of the local human. */
static void script_give_task(void)
{
    static const vec3 rot[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    const int human = script_player()->human_id;
    char mod[SCRIPT_LINE_SIZE], *name;
    int type, item;

    script_result = 0;
    strcpy(mod, script_key);
    name = strchr(mod, ':');
    if (human < 0 || name == NULL)
        return;
    *name++ = 0;
    type = item_mods_find(mod, name);
    if (type < 0) {
        fprintf(stderr, "SMOKE script give: no item %s\n", script_key);
        return;
    }
    while (sr_humans[human].inventory[script_hand].count > 0)
        deleteitem(sr_humans[human].inventory[script_hand].items[0]);
    item = (int)createitem(type, &sr_humans[human].bones[2].pos, NULL, rot);
    script_result = item >= 0 && linkitem((uint32_t)item, UINT32_MAX, human, script_hand);
    fprintf(stderr, "SMOKE script give %s type=%d item=%d hand=%d ok=%d\n", script_key, type, item, script_hand, script_result);
}

static float script_place[4];

/* The place on the ground that a step names, from the local human, and the axes of a thing that looks at the human. */
static void script_find_place(vec3 *at, vec3 rot[3])
{
    const Human *human = &sr_humans[script_player()->human_id];
    vec3 ahead, right, down;

    ahead.x = -human->bones[2].rot[2].x;
    ahead.y = 0.0f;
    ahead.z = -human->bones[2].rot[2].z;
    normalizevector(&ahead, &ahead);
    right.x = -ahead.z;
    right.y = 0.0f;
    right.z = ahead.x;
    *at = human->bones[2].pos;
    scaleaddvectors(at, at, &ahead, script_place[0]);
    scaleaddvectors(at, at, &right, script_place[1]);
    down = *at;
    down.y -= 8.0f;
    if (lineintersectlevel(&at->x, &down.x, 1))
        at->y = sr_data_intersect.pos[1];
    at->y += script_place[2];
    /* The front of an object is -z. */
    rot[0].x = -right.x; rot[0].y = 0.0f; rot[0].z = -right.z;
    rot[1].x = 0.0f; rot[1].y = 1.0f; rot[1].z = 0.0f;
    rot[2] = ahead;
}

/* On the main thread: play an effect in front of the local human. */
static void script_effect_task(void)
{
    const int effect = effect_mods_find("", script_key);
    EffectSource source = {0};

    script_result = 0;
    if (script_player()->human_id < 0 || effect < 0) {
        fprintf(stderr, "SMOKE script effect: no effect %s\n", script_key);
        return;
    }
    script_find_place(&source.pos, source.rot);
    source.strength = 1.0f;
    effect_play(effect, &source);
    script_result = 1;
    fprintf(stderr, "SMOKE script effect %s number=%d at %.2f %.2f %.2f, %d parts\n", script_key, effect, source.pos.x, source.pos.y, source.pos.z, effects_part_count());
}

static int script_placed = -1;

/* On the main thread: put a new object of a mod in front of the local human. */
static void script_place_task(void)
{
    const Human *human = &sr_humans[script_player()->human_id];
    char mod[SCRIPT_LINE_SIZE], *name;
    vec3 at, rot[3];
    float low = 0.0f;
    int type, object, k;

    script_result = 0;
    strcpy(mod, script_key);
    name = strchr(mod, ':');
    if (script_player()->human_id < 0 || name == NULL)
        return;
    *name++ = 0;
    type = strcmp(mod, "overrosa") == 0 ? mod_game_find(MOD_TARGET_VEHICLE, name) : object_mods_find(mod, name);
    if (type < 0) {
        fprintf(stderr, "SMOKE script place: no object %s\n", script_key);
        return;
    }
    script_find_place(&at, rot);
    for (k = 0; k < sr_data_objecttype[type].num_particles; k++)
        low = fminf(low, sr_data_objecttype[type].particles[k].pos.y);
    at.y -= low;
    rotateorientation(rot, &rot[1], script_place[3] * 0.017453292f);
    object = createobject(type, &at, NULL, rot, 0);
    script_result = object >= 0;
    script_placed = object;
    fprintf(stderr, "SMOKE script place %s type=%d object=%d at %.2f %.2f %.2f, head %.2f %.2f %.2f, human %.2f %.2f %.2f, ahead %.2f %.2f\n", script_key, type,
            object, at.x, at.y, at.z, human->bones[2].pos.x, human->bones[2].pos.y, human->bones[2].pos.z, human->pos.x, human->pos.y, human->pos.z,
            rot[2].x, rot[2].z);
}

/* On the main thread: count the windows that are whole. */
static void script_glass_task(void)
{
    const vec3 *from = &sr_humans[script_player()->human_id].pos;
    const Area *area = &sr_data_area[0];
    float nearest = 1e9f;
    vec3 place = {0};
    int i, k, face, buildings = 0, vehicles = 0, near_30 = 0, near_100 = 0;

    script_result = script_player()->human_id >= 0;
    if (!script_result)
        return;
    for (i = 0; i < area->num_sectors; i++) {
        const BlockSector *sector = &((const BlockSector *)&sr_data_area_sector.records)[i];

        for (k = 0; k < 512 && sector->used; k++) {
            const uint32_t word = sector->interior[k];
            const AreaBlock *type = &sr_data_area_block[word & 0xffff];

            for (face = 0; word >> 29 == 4 && face < type->num_hideable; face += 2) {
                const int *corners = ((const int(*)[4])(uintptr_t)type->faces)[face];
                const vec3 *verts = (const vec3 *)(uintptr_t)type->verts;
                vec3 at;
                float distance;

                if (word >> 16 & 1u << face)
                    continue;
                at.x = area->origin.x + ((float)(sector->pos[0] * 8 + (k & 7)) + (verts[corners[0]].x + verts[corners[2]].x) * 0.5f) * area->block_size;
                at.y = area->origin.y + ((float)(sector->pos[1] * 8 + (k >> 6)) + (verts[corners[0]].y + verts[corners[2]].y) * 0.5f) * area->block_size;
                at.z = area->origin.z + ((float)(sector->pos[2] * 8 + (k >> 3 & 7)) + (verts[corners[0]].z + verts[corners[2]].z) * 0.5f) * area->block_size;
                distance = (float)vectordistance(from, &at);
                buildings++;
                near_30 += distance < 30.0f;
                near_100 += distance < 100.0f;
                if (distance < nearest) {
                    nearest = distance;
                    place = at;
                }
            }
        }
    }
    for (i = 0; i < SR_OBJECT_CAPACITY; i++)
        for (face = 0; sr_objects[i].active && face < sr_objects[i].num_faces; face++)
            vehicles += sr_objects[i].faces[face].is_window == 1 && sr_objects[i].faces[face].health > 0;
    fprintf(stderr, "SMOKE script glass buildings=%d near_30m=%d near_100m=%d vehicles=%d waiting=%d nearest=%.1f at %.1f %.1f %.1f human %.1f %.1f %.1f sprites=%d\n",
            buildings, near_30, near_100, vehicles, blast_glass_waiting(), nearest, place.x, place.y, place.z, from->x, from->y, from->z, (int)sr_data_numofsprites);
}

/* On the main thread: break the last placed object. */
static void script_destroy_task(void)
{
    script_result = script_placed >= 0 && sr_objects[script_placed].active;
    if (script_result)
        applydamageobject(script_placed, sr_objects[script_placed].health);
    script_placed = -1;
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
        else if (!strcmp(word, "fire"))
            mask |= SCRIPT_HELD_FIRE;
        else if (!strcmp(word, "e"))
            mask |= SCRIPT_HELD_E;
        else if (!strcmp(word, "g"))
            mask |= SCRIPT_HELD_G;
        else if (!strcmp(word, "h"))
            mask |= SCRIPT_HELD_H;
        else if (!strcmp(word, "j"))
            mask |= SCRIPT_HELD_J;
        else if (!strcmp(word, "c"))
            mask |= SCRIPT_HELD_C;
        else if (!strcmp(word, "pageup"))
            mask |= SCRIPT_HELD_PAGE_UP;
        else if (!strcmp(word, "pagedown"))
            mask |= SCRIPT_HELD_PAGE_DOWN;
        else if (!strcmp(word, "tab"))
            mask |= SCRIPT_HELD_TAB;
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
        } else if (!strcmp(step->word, "cruise") && sscanf(text, "%d %f %f %f", &step->count, &step->a, &step->b, &step->c) == 4 && step->count > 0 &&
                   step->count <= 10000 && step->a >= 0.0f && step->a <= 5.0f && step->b >= 1.0f && step->b <= 300.0f && step->c >= -90.0f &&
                   step->c <= 90.0f) {
        } else if (!strcmp(step->word, "wreck") && sscanf(text, "%d", &step->count) == 1 && step->count >= 1 && step->count <= 50) {
        } else if (!strcmp(step->word, "cleanup") && *text == 0) {
        } else if (!strcmp(step->word, "explode") && sscanf(text, "%f %f", &step->a, &step->b) == 2 && step->a >= 0.0f && step->a <= 1.0f &&
                   step->b >= 0.0f && step->b <= 1.0f) {
        } else if (!strcmp(step->word, "buy") && sscanf(text, "%d %d", &step->count, &script_parse_got) == 2 && step->count >= 3 && step->count <= 11 &&
                   script_parse_got >= 1 && script_parse_got <= 20) {
            step->b = (float)script_parse_got; /* the choice; the field "every" belongs to other steps */
        } else if (!strcmp(step->word, "blast") && sscanf(text, "%f %f", &step->a, &step->b) == 2 && step->a >= 0.0f && step->a <= 1.0f &&
                   step->b >= 0.0f && step->b <= 1.0f) {
        } else if (!strcmp(step->word, "chaos") && ((script_parse_got = sscanf(text, "%d %f %f %f %f %f %f", &step->count, &step->a, &step->b, &step->c, &step->d, &step->e, &step->f)) == 4 || script_parse_got == 7) &&
                   step->count > 0 && step->count <= 100000 && step->a >= 0.0f && step->a <= 0.05f && step->b >= 0.0f && step->b <= 0.05f &&
                   step->c >= 0.0f && step->c <= 0.05f && (script_parse_got == 4 || (step->d >= 0.0f && step->d <= 500.0f && step->e >= 0.0f &&
                   step->e <= 500.0f && step->f > 0.0f && step->f <= 50.0f))) {
            if (script_parse_got == 4)
                step->d = step->e = step->f = 0.0f;
        } else if (!strcmp(step->word, "spawn_car") && ((script_parse_got = sscanf(text, "%d %f %f %f", &step->count, &step->a, &step->b, &step->c)) == 1 ||
                   script_parse_got == 4 || script_parse_got == 3) && step->count > 0 && step->count <= 200) {
            if (script_parse_got == 1) {
                step->a = 0.0f;
                step->b = 6.0f;
            }
            if (script_parse_got != 4)
                step->c = 0.0f;
            if (step->a < 0.0f || step->a > 12.0f || step->b < 1.0f || step->a + step->b > 13.0f || (step->c != 0.0f && step->c != 1.0f)) {
                fprintf(stderr, "SMOKE script: line %d is not a step of the grammar\n", number);
                fclose(file);
                return 0;
            }
        } else if (!strcmp(step->word, "spawn_crowd") && sscanf(text, "%d", &step->count) == 1 &&
                   step->count > 0 && step->count <= 200) {
        } else if (!strcmp(step->word, "list_players") && sscanf(text, "%d", &step->count) == 1 && step->count > 0 && step->count <= 200) {
        } else if (!strcmp(step->word, "gametype") && sscanf(text, "%d", &step->count) == 1 && step->count >= 0 && step->count <= 4) {
        } else if (!strcmp(step->word, "appearance") && (step->c = step->d = 0.0f, sscanf(text, "%f %f %f %f", &step->a, &step->b, &step->c, &step->d) >= 2) && step->a >= 0.0f &&
                   step->a < 4096.0f && step->b >= 0.0f && (step->b <= 8.0f || step->b == 255.0f) && step->c >= 0.0f && step->c < 8.0f &&
                   (step->d == 0.0f || (step->d >= 0.5f && step->d <= 2.0f))) {
        } else if (!strcmp(step->word, "variants") && (got = 0, sscanf(text, "%f %f %n", &step->a, &step->b, &got) >= 2) && got > 0 && text[got] != 0 &&
                   step->a >= 0.0f && step->a < 4096.0f && step->b >= 0.0f && step->b <= 8.0f) {
            strcpy(step->text, text + got);
        } else if (!strcmp(step->word, "sun") && sscanf(text, "%f", &step->a) == 1 && step->a >= 0.0f && step->a <= 360.0f) {
        } else if (!strcmp(step->word, "timelapse") && sscanf(text, "%f %f %d", &step->a, &step->b, &step->count) == 3 && step->a >= 0.0f &&
                   step->a <= 720.0f && step->b >= 0.0f && step->b <= 720.0f && step->count > 0 && step->count <= 100000) {
        } else if (!strcmp(step->word, "meteor") && text[0] == 0) {
        } else if (!strcmp(step->word, "year") && sscanf(text, "%f", &step->a) == 1 && step->a >= 0.0f && step->a <= 1.0f) {
        } else if (!strcmp(step->word, "moon") && sscanf(text, "%f", &step->a) == 1 && step->a >= 0.0f && step->a <= 1.0f) {
        } else if (!strcmp(step->word, "shadows") && sscanf(text, "%d %f %f", &step->count, &step->b, &step->c) == 3 &&
                   step->count >= 0 && step->count <= 1 && (step->b == 0.0f || step->b == 1.0f) && (step->c == 0.0f || step->c == 1.0f)) {
        } else if (!strcmp(step->word, "phase") && sscanf(text, "%d", &step->count) == 1 && step->count >= 1 && step->count <= 3) {
        } else if ((!strcmp(step->word, "wait") || !strcmp(step->word, "menu_wait")) && sscanf(text, "%d", &step->count) == 1 && step->count > 0 && step->count <= 100000) {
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
        } else if ((!strcmp(step->word, "aim") || !strcmp(step->word, "destroy") || !strcmp(step->word, "glass")) && *text == 0) {
        } else if (!strcmp(step->word, "help") && (!strcmp(text, "on") || !strcmp(text, "off"))) {
            step->count = !strcmp(text, "on");
        } else if (!strcmp(step->word, "wheel") && sscanf(text, "%d", &step->count) == 1 && step->count >= -20 && step->count <= 20 && step->count != 0) {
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
        } else if (!strcmp(step->word, "give")) {
            if (sscanf(text, "%79s %d", step->text, &step->count) != 2 || strchr(step->text, ':') == NULL || step->count < 0 || step->count > 1) {
                fprintf(stderr, "SMOKE script: line %d is not a step of the grammar\n", number);
                fclose(file);
                return 0;
            }
        } else if (!strcmp(step->word, "place") && sscanf(text, "%79s %f %f %f %f", step->text, &step->a, &step->b, &step->c, &step->d) == 5 &&
                   strchr(step->text, ':') != NULL) {
            /* The step has its values. */
        } else if (!strcmp(step->word, "effect") && sscanf(text, "%79s %f %f %f", step->text, &step->a, &step->b, &step->c) == 4 &&
                   strchr(step->text, ':') != NULL) {
            step->d = 0.0f;
        } else if (!strcmp(step->word, "heard") && strchr(text, ':') != NULL && strchr(text, ' ') == NULL && strlen(text) < 80) {
            strcpy(step->text, text);
        } else if ((!strcmp(step->word, "mark") || !strcmp(step->word, "motion")) && *text != 0 && strlen(text) < 40 && strpbrk(text, "/\\: ") == NULL) {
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
        } else if (!strcmp(step->word, "give") || !strcmp(step->word, "heard")) {
            script_key = step->text;
            script_hand = step->count;
            if (!run_on_main(!strcmp(step->word, "give") ? script_give_task : script_heard_task))
                return 0;
            if (!script_result)
                return fail(!strcmp(step->word, "give") ? "the item did not go in the hand" : "the sound did not play");
        } else if (!strcmp(step->word, "place") || !strcmp(step->word, "effect")) {
            script_key = step->text;
            script_place[0] = step->a;
            script_place[1] = step->b;
            script_place[2] = step->c;
            script_place[3] = step->d;
            if (!run_on_main(!strcmp(step->word, "place") ? script_place_task : script_effect_task))
                return 0;
            if (!script_result)
                return fail(!strcmp(step->word, "place") ? "the object is not in the world" : "the effect did not play");
        } else if (!strcmp(step->word, "glass")) {
            if (!run_on_main(script_glass_task))
                return 0;
            if (!script_result)
                return fail("there is no local human");
        } else if (!strcmp(step->word, "destroy")) {
            if (!run_on_main(script_destroy_task))
                return 0;
            if (!script_result)
                return fail("there is no object of a place step");
        } else if (!strcmp(step->word, "motion")) {
            script_key = step->text;
            if (!run_on_main(script_motion_task))
                return 0;
            if (!script_result)
                return fail("a place or a speed is not a finite number");
        } else if (!strcmp(step->word, "mark")) {
            strcpy(script_mark_name, step->text);
            frame_log_phase++;
            /* The place of the part in the video of SR_SMOKE_VIDEO, to cut it out later. */
            fprintf(stderr, "SMOKE mark %s video_frame=%ld\n", step->text, InterlockedCompareExchange(&video_frames, 0, 0));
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
        } else if (!strcmp(step->word, "menu_wait")) {
            if (!wait_screen(NULL, (unsigned)step->count, 0, STEP_MS, "script menu wait"))
                return 0;
        } else if (!strcmp(step->word, "phase")) {
            script_phase = step->count;
            if (!run_on_main(script_phase_task))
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
            script_spawn_first = (int)step->a;
            script_spawn_kinds = step->b >= 1.0f ? (int)step->b : 6;
            script_spawn_drivers = (int)step->c;
            if (!run_on_main(!strcmp(step->word, "spawn_car") ? script_cars_task : script_crowd_task))
                return 0;
        } else if (!strcmp(step->word, "cruise")) {
            int n;

            script_cruise[0] = step->a;
            script_cruise[1] = step->b;
            script_cruise[2] = step->c * 3.14159265f / 180.0f;
            for (n = 0; n < step->count; n++) {
                if (!run_on_main(script_cruise_task) || !wait_screen(game_screen, 1, 0, STEP_MS, "script cruise") || !script_tick())
                    return 0;
            }
        } else if (!strcmp(step->word, "wreck")) {
            script_wreck_every = step->count;
            if (!run_on_main(script_wreck_task))
                return 0;
        } else if (!strcmp(step->word, "cleanup")) {
            if (!run_on_main(script_cleanup_task))
                return 0;
        } else if (!strcmp(step->word, "explode")) {
            script_explode[0] = step->a;
            script_explode[1] = step->b;
            if (!run_on_main(script_explode_task))
                return 0;
        } else if (!strcmp(step->word, "buy")) {
            script_buy_menu = step->count;
            script_buy_choice = (int)step->b;
            for (script_buy_phase = 0; script_buy_phase < 3; script_buy_phase++) {
                if (!run_on_main(script_buy_task) || !wait_screen(game_screen, 1, 0, STEP_MS, "script buy") || !script_tick())
                    return 0;
            }
        } else if (!strcmp(step->word, "blast")) {
            script_blast[0] = step->a;
            script_blast[1] = step->b;
            script_chaos_point_set = 0; /* the singularity goes to the load that is in front of the camera now */
            if (!run_on_main(script_blast_task))
                return 0;
        } else if (!strcmp(step->word, "chaos")) {
            int n;

            script_chaos[0] = step->a;
            script_chaos[1] = step->b;
            script_chaos[2] = step->c;
            script_chaos_camera[0] = step->d;
            script_chaos_camera[1] = step->e;
            script_chaos_camera[2] = step->f;
            script_chaos_frames = step->count;
            if (step->d > 0.0f) {
                if (!script_chaos_camera_on) {
                    script_chaos_point_set = 0;
                    script_chaos_turn0 = 0.0f;
                    script_chaos_find_point();
                    script_camera_capture();
                } else {
                    script_chaos_turn0 = script_chaos_turn_end;
                }
                script_chaos_camera_on = 1;
            } else {
                script_chaos_point_set = 0;
            }
            for (n = 0; n < step->count; n++) {
                script_chaos_frame = n;
                if (!run_on_main(script_chaos_task) || !wait_screen(game_screen, 1, 0, STEP_MS, "script chaos") || !script_tick())
                    return 0;
            }
        } else if (!strcmp(step->word, "appearance")) {
            WireAppearance appearance;

            memset(&appearance, 0, sizeof appearance);
            appearance.entity = WIRE_LOOK_HUMAN;
            appearance.index = (uint16_t)step->a;
            appearance.body = (uint8_t)step->b;
            appearance.skin = (uint8_t)step->c;
            appearance.scale = (uint8_t)(step->d * 64.0f);
            scene_appearance_force(&appearance);
        } else if (!strcmp(step->word, "variants")) {
            const BodyCatalogEntry *entry = body_catalog_find(body_mods_catalog(), BODY_FOR_HUMAN, (int)step->b);
            WireAppearance appearance;
            char why[BODY_CHOICE_ISSUE_SIZE] = "there is no body with this number";

            memset(&appearance, 0, sizeof appearance);
            appearance.entity = WIRE_LOOK_HUMAN;
            appearance.index = (uint16_t)step->a;
            appearance.body = (uint8_t)step->b;
            appearance.has_parts = 1;
            if (entry == NULL || !body_record_choose(&entry->record, step->text, &appearance.parts, why, sizeof why)) {
                fprintf(stderr, "SMOKE script: variants: %s\n", why);
                return 0;
            }
            scene_appearance_force(&appearance);
        } else if (!strcmp(step->word, "sun")) {
            cl_sun_tilt_test = step->a;
        } else if (!strcmp(step->word, "timelapse")) {
            int n;

            for (n = 1; n <= step->count; n++) {
                cl_sun_tilt_test = fmod(step->a + ((double)step->b - step->a) * n / step->count, 360.0);
                if (!wait_screen(game_screen, 1, 0, STEP_MS, "script timelapse") || !script_tick())
                    return 0;
            }
        } else if (!strcmp(step->word, "year")) {
            cl_year_test = step->a;
        } else if (!strcmp(step->word, "moon")) {
            cl_moon_phase_test = step->a;
        } else if (!strcmp(step->word, "meteor")) {
            cl_meteor_test = 1;
        } else if (!strcmp(step->word, "shadows")) {
            cl_shadow_models = step->count;
            cl_shadow_buildings = (int)step->b;
            cl_shadow_interiors = (int)step->c;
        } else if (!strcmp(step->word, "list_players")) {
            script_list_players = step->count;
            if (!run_on_main(script_crowd_list_task))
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
        } else if (!strcmp(step->word, "help")) {
            script_help = step->count;
            if (!run_on_main(script_help_task))
                return 0;
        } else if (!strcmp(step->word, "wheel")) {
            script_wheel = step->count;
            if (!run_on_main(script_wheel_task))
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
            const SmokeFrame view = snapshot();

            InterlockedExchange(&script_held_request, (LONG)step->b);
            /* A menu has no ticks of the game, so it counts frames. */
            if (!game_screen(&view)) {
                const int ok = wait_screen(NULL, step->count, 0, STEP_MS, "script keys in a menu");

                InterlockedExchange(&script_held_request, 0);
                if (!ok || !wait_screen(NULL, INPUT_FRAMES, 0, STEP_MS, "script keys up"))
                    return 0;
                continue;
            }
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
