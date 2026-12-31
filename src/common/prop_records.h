/* The records of props: the sections of content/<file>.ini with type=prop.
 *
 * A prop is a thing of the world that is no vehicle and no item: a crate, a table, a statue, a door or a chest. Its body is a box. In the game it is
 * an object with no engine (src/game/props.c). The code here has no dependency on the game.
 */
#ifndef SR_PROP_RECORDS_H
#define SR_PROP_RECORDS_H

#include <stddef.h>

#include "mod_containers.h"
#include "mod_parts.h"
#include "mod_records.h"
#include "mod_states.h"

#define PROP_PROMPT_SIZE 64

typedef struct PropRecord {
    char name[MOD_NAME_SIZE];
    char title[MOD_TITLE_SIZE];
    float mass;
    float size[3]; /* width, height, length */
    char model[MOD_REF_SIZE];
    char texture[MOD_REF_SIZE];
    int is_static;
    int health;   /* 0: it does not break */
    int lifetime; /* ticks. 0: it stays */
    char prompt[PROP_PROMPT_SIZE];
    char open_prompt[PROP_PROMPT_SIZE];  /* in place of prompt while it is closed */
    char close_prompt[PROP_PROMPT_SIZE]; /* in place of prompt while it is open */
    char locked_prompt[PROP_PROMPT_SIZE];
    float use_distance;
    ModDoor door;
    ModContainer container;
    EntityLook look;
    LookLoops loops;
    ModStates states;
    ModSale sale;
} PropRecord;

extern const ModType mod_type_prop;

/* Say if a prop keeps its place, but for the turn of its hinge. */
int prop_is_fixed(const PropRecord *record);

/* Write the line that a player sees near a prop, with the name of its use key in place of each {use_key}. The text is empty when there is no line. */
void prop_prompt_text(char *out, size_t size, const PropRecord *record, int is_open, int is_locked, const char *use_key);

#endif /* SR_PROP_RECORDS_H */
