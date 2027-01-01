/* The records of new vehicle types: the sections of content/<file>.ini with type=vehicle (slice S4 of docs/modular.md).
 *
 * A car starts from a base car of the game (the key "parent") and changes it with a few numbers, or it has a body of its own (overrosa:custom). The
 * rows of the keys are in vehicle_records.c and mod_parts.c. The code has no dependency on the game.
 */
#ifndef SR_VEHICLE_RECORDS_H
#define SR_VEHICLE_RECORDS_H

#include "mod_parts.h"
#include "mod_records.h"
#include "mod_states.h"

/* The first 7 bases are cars of the 16 point builder, then the van, the minivan and the truck. */
#define VEHICLE_BASE_CARS 7
#define VEHICLE_BASE_TRUCK 9
/* The trailer has no engine (state 0): no power, no shop and no traffic. */
#define VEHICLE_BASE_TRAILER 10
/* The bases that name a body of the game. */
#define VEHICLE_BASES_FIXED 11
/* overrosa:custom: the body is a list of particles, bonds, faces and wheels in the keys of the section (slice S5). */
#define VEHICLE_BASE_CUSTOM 11
#define VEHICLE_BASES 12
#define VEHICLE_CABINS 5
#define VEHICLE_BODIES 4

/* The size of the body of each base, in the order of the names (MOD_TARGET_VEHICLE of mod_names.h) and of the table of the game
 * (vehicle_types.c). */
extern const float vehicle_base_size[VEHICLE_BASES][3];

/* The limits of a custom body. The object type of the game holds 64 particles, 256 bonds, 256 faces, 32 wheels and 7 seats. */
#define VEHICLE_SHAPE_PARTICLES 64
#define VEHICLE_SHAPE_BONDS 256
#define VEHICLE_SHAPE_FACES 256
#define VEHICLE_SHAPE_WHEELS 8
#define VEHICLE_SHAPE_SEATS 7

typedef struct VehicleFace {
    unsigned char corners; /* 3 or 4 */
    unsigned char window;
    unsigned char v[4];
    float armor;
} VehicleFace;

typedef struct VehicleWheel {
    unsigned char a, b;
    float weight_b; /* the wheel sits at this part of the line from particle a to particle b */
    float radius, mass, ride;
} VehicleWheel;

/* The body of overrosa:custom. Each list is dense: the key of the entry n comes after the entry n-1. */
typedef struct VehicleShape {
    int particle_count, bond_count, face_count, wheel_count, seat_count;
    float particle[VEHICLE_SHAPE_PARTICLES][4]; /* x, y, z and the mass */
    unsigned char bond[VEHICLE_SHAPE_BONDS][2];
    VehicleFace face[VEHICLE_SHAPE_FACES];
    VehicleWheel wheel[VEHICLE_SHAPE_WHEELS];
    float seat[VEHICLE_SHAPE_SEATS][3];
} VehicleShape;

/* Which tuning keys a record has: a bit for each, because 0 is a good value for all of them. */
#define VEHICLE_TUNE_AXLE_FRONT 1
#define VEHICLE_TUNE_AXLE_REAR 2
#define VEHICLE_TUNE_WHEEL_RIDE 4

typedef struct VehicleRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE];
    int parent; /* the number of a vehicle of the game (MOD_TARGET_VEHICLE) */
    /* 0 keeps the value of the base car. */
    float mass;
    /* A scale of the body: width, height and length. 1 keeps the base car. */
    float scale[3];
    /* The size of the body in meters (width, height, length) in place of the scale. 0 keeps the scale. */
    float size[3];
    /* The cabin shape (1 to VEHICLE_CABINS) and the body shape (1 to VEHICLE_BODIES) of a car of the 16 point builder. 0 keeps the base. */
    int cabin;
    int body;
    /* A model and a texture of the same mod by name, for the draw. Empty keeps the model that the game makes. */
    char model[MOD_REF_SIZE];
    char texture[MOD_REF_SIZE];
    /* The place of the axles on the line between the two body particles that the base uses (0 to 1). */
    float axle_front, axle_rear;
    int tune; /* the VEHICLE_TUNE bits of the keys that the record has */
    /* The body of overrosa:custom: the number of the first particles that are the frame (0 is all), the state of the object (0 a prop that the
     * physics moves, 1 a car) and the shape. */
    int frame;
    int state;
    float axle_width, wheelbase;
    VehicleShape shape;
    ModDrive drive;
    ModWheel wheel;
    ModSale sale;
    EntityLook look; /* the events engine_start and engine_stop */
    LookLoops loops;
    ModStates states;
    int traffic; /* server: how often the bots of the traffic drive the car, next to the other cars of the mods. 0 is never */
} VehicleRecord;

extern const ModType mod_type_vehicle;

/* The scale of a record: the key "scale", or the key "size" divided by the size of the base body. Return 0 when the base has no such
 * size or the result is out of the range of the limits (the parser refuses such a record). */
int vehicle_record_scale(const VehicleRecord *record, float scale[3]);

#endif /* SR_VEHICLE_RECORDS_H */
