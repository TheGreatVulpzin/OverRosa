/* The records of new vehicle types (slice S4 of docs/modular.md).
 *
 * A section of a file content/<file>.ini with type=vehicle is one car. A car starts from a base car of the game (the key
 * "base") and changes it with a few numbers: the mass, the power and a scale of the body. The code here reads
 * the text and checks every field against a limit. It has no dependency on the game, so the server, the client, the host,
 * the pack tool and a test program all read the same record from the same text.
 *
 * The keys "price" and "shop" are the server group (D9): item_records_shared_text cuts them out for a client, the same as
 * for an item, and the parser zeroes them when the "client" flag is set.
 */
#ifndef SR_VEHICLE_RECORDS_H
#define SR_VEHICLE_RECORDS_H

#include <stddef.h>

#include "content_limits.h"

#define VEHICLE_RECORD_NAME_SIZE 64
#define VEHICLE_RECORD_TITLE_SIZE 32
#define VEHICLE_ISSUE_TEXT_SIZE 96
#define VEHICLE_FILE_MAX_SECTIONS 256
/* The first 7 bases are cars of the 16 point builder, then the van, the minivan and the truck. */
#define VEHICLE_BASE_CARS 7
#define VEHICLE_BASE_TRUCK 9
#define VEHICLE_BASES 10
#define VEHICLE_CABINS 5
#define VEHICLE_BODIES 4

/* The names of the base cars, in the order of the table of the game (vehicle_types.c). */
extern const char *const vehicle_base_names[VEHICLE_BASES];
extern const float vehicle_base_size[VEHICLE_BASES][3];

typedef struct VehicleRecord {
    char name[VEHICLE_RECORD_NAME_SIZE];
    /* Shared group. */
    char title[VEHICLE_RECORD_TITLE_SIZE];
    int base; /* an index of vehicle_base_names */
    /* 0 keeps the value of the base car. */
    float mass;
    float power;
    /* A scale of the body: width, height and length. 1 keeps the base car. */
    float scale[3];
    /* The size of the body in meters (width, height, length) in place of the scale. 0 keeps the scale. */
    float size[3];
    /* 0 keeps the value of the base car. */
    float wheel_mass;
    float wheel_radius;
    /* The cabin shape (1 to VEHICLE_CABINS) and the body shape (1 to VEHICLE_BODIES) of a car of the 16 point builder. 0 keeps the base. */
    int cabin;
    int body;
    /* A model and a texture of the same mod by name, for the draw. Empty keeps the model that the game makes. */
    char model[VEHICLE_RECORD_NAME_SIZE];
    char texture[VEHICLE_RECORD_NAME_SIZE];
    /* A model and a texture for each wheel of the car, by name. Empty keeps the wheel of the game. */
    char wheel_model[VEHICLE_RECORD_NAME_SIZE];
    char wheel_texture[VEHICLE_RECORD_NAME_SIZE];
    /* Server group. */
    int price; /* 0 keeps the price of the base car */
    int shop;  /* 1: the car market sells the car */
    int traffic; /* 1: the bots of the traffic drive the car too */
} VehicleRecord;

typedef struct VehicleIssue {
    int line;
    char section[VEHICLE_RECORD_NAME_SIZE];
    char text[VEHICLE_ISSUE_TEXT_SIZE];
} VehicleIssue;

typedef struct VehicleParse {
    VehicleRecord *records; /* room for "max" records */
    int max;
    int count;
    VehicleIssue *issues; /* room for "max_issues" issues */
    int max_issues;
    int issue_count;
    /* 1 for a client: the server group stays zero. */
    int client;
} VehicleParse;

/* The scale of a record: the key "scale", or the key "size" divided by the size of the base body. Return 0 when the base has no such
 * size or the result is out of the range of the limits (the parser refuses such a record). */
int vehicle_record_scale(const VehicleRecord *record, float scale[3]);

/* Read the text of one file (the text that content_filter makes for the type "vehicle"). Each good section adds a record.
 * A bad section adds an issue and no record, and the other sections stay. Return the number of records that the call
 * added, or -1 when the text is over the limit of the file. */
int vehicle_records_parse(VehicleParse *parse, const char *text, size_t length);

/* Say if a text is good: at least one section and no issue. Return NULL when it is good, or the text of the first issue,
 * with the line, in "why". */
const char *vehicle_records_check(const char *text, size_t length, char *why, size_t why_size);

#endif /* SR_VEHICLE_RECORDS_H */
