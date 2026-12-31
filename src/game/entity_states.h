/* The states of the items, the vehicles and the props now: the ones of the game (EntityState) and the own ones of a mod (mod_states.h). This is the one
 * place that knows them. The conditions, the sounds, the effects, the lights and the parts all ask here.
 *
 * The server changes an own state (action=set_state), and it tells each client what is different from the record. The client knows most states of the
 * game itself, because it sees the door, the engine and the driver. It does not know the brake and the health of a vehicle, so the server tells them
 * too, but only for a vehicle with a record that uses them. */
#ifndef SR_ENTITY_STATES_H
#define SR_ENTITY_STATES_H

#include "mod_states.h"

typedef enum StatesOf { STATES_ITEM, STATES_OBJECT, STATES_KINDS } StatesOf;

/* What the server tells about one thing. */
typedef struct ToldStates {
    uint32_t own;  /* one bit for each own state in the order of the record */
    unsigned game; /* STATE_BIT of ENTITY_BRAKE and ENTITY_BROKEN */
} ToldStates;

#ifdef SR_OVERROSA_TABLES

/* The records changed. */
void entity_states_reload(void);

/* A new thing has the index. */
void entity_states_created(StatesOf kind, int index);

/* What the record of the thing says about its states, its lights and its parts, or NULL with no record. "mod" can be NULL. */
const ModStates *entity_states_record(StatesOf kind, int index, const char **mod);

/* The states of the game that the thing has now (STATE_BIT). */
unsigned entity_states_game(StatesOf kind, int index);
/* The own states that are on. */
uint32_t entity_states_own(StatesOf kind, int index);
/* Say if a thing is in a state, by its number (entity_state_number). A thing that does not have the state is not in it. */
int entity_state_is(StatesOf kind, int index, int number);

/* Change an own state. "value" is an ActionValue. A piece on a mount changes with its gun, so a flashlight on a gun gets the state too. Return 1 when
 * something changed. */
int entity_state_set(StatesOf kind, int index, int number, int value);

/* Tell the clients what changed. Server only. */
void entity_states_tick(void);

/* A client asks this function for what the server told. It returns 0 for a thing with nothing told. */
void entity_states_set_told(int (*told)(StatesOf kind, int index, ToldStates *out));

#else

static __inline void entity_states_created(StatesOf kind, int index) { (void)kind; (void)index; }
static __inline int entity_state_is(StatesOf kind, int index, int number) { (void)kind; (void)index; (void)number; return 0; }
static __inline int entity_state_set(StatesOf kind, int index, int number, int value) { (void)kind; (void)index; (void)number; (void)value; return 0; }
static __inline void entity_states_tick(void) {}

#endif

#endif /* SR_ENTITY_STATES_H */
