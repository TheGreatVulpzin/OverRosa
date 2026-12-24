/* The script machine of the mods, the same on the server and on the client (docs/modular.md, section 8). It runs Lua 5.5 with the
 * changes of third_party/lua. It knows nothing of the game: the host module, the client or another server adds its own functions
 * through script_vm_lua.
 *
 * A script gets no file, no network, no native code and no bytecode, and a table has no finalizer. Its memory and its steps have a
 * limit. A step is a call, a jump back in a loop, or a part of a long function such as the search in a text. The count of the steps
 * decides when a script stops, so the result is about the same on each PC. The clock is only the last guard.
 *
 * One machine belongs to one thread. Only script_vm_spend raises an error of Lua. */
#ifndef OR_SCRIPT_VM_H
#define OR_SCRIPT_VM_H

#include <stddef.h>
#include <stdint.h>

struct lua_State;

typedef struct ScriptVm ScriptVm;

/* The free stack of the program, in bytes, that a call here can need in a build with optimization. Lua stops a recursion after 200
 * levels, and that takes about 300 KB. A call inside another call starts a new recursion, so it is refused when the first one already
 * used 128 KB. */
#define SCRIPT_STACK (512 * 1024)

/* The time in microseconds from any fixed point. It never goes back. */
typedef int64_t (*ScriptClock)(void *user);

typedef struct {
    size_t memory;       /* The most bytes that the script can hold. A machine with no script uses about 20 KB. */
    size_t source;       /* The longest source text in bytes. The time of the compiler grows faster than the text. */
    unsigned seed;       /* For the hash of the texts and for math.random. Take it from a random source of the system. */
    ScriptClock clock;   /* NULL: no guard of the time. */
    void *user;          /* For the clock and for script_vm_user. */
} ScriptSetup;

typedef struct {
    int64_t steps;         /* The steps that the call can use. */
    int64_t microseconds;  /* The guard of the time. 0: no guard. */
} ScriptBudget;

typedef enum {
    SCRIPT_OK,
    SCRIPT_ERROR,        /* The script has an error. */
    SCRIPT_OVER_BUDGET,  /* The steps or the time ended. */
    SCRIPT_NO_MEMORY,    /* The memory limit. */
    SCRIPT_REFUSED       /* The source is empty, too long or bytecode. */
} ScriptResult;

/* The most bytes of a problem text, with the zero at the end. The text has no control character. */
#define SCRIPT_PROBLEM 256

/* Makes a machine with the safe libraries. NULL: no memory. */
ScriptVm *script_vm_open(const ScriptSetup *setup);
void script_vm_close(ScriptVm *vm);

/* A function of the host that works with the state. It gets an empty stack of its own. It can use each call of the API of Lua: an error
 * of Lua in it, such as no memory, ends the function and comes back as a result. So it must not hold a block of malloc or a lock. */
typedef void (*ScriptFunction)(struct lua_State *state, void *data);

/* Runs a function of the host with a budget. The function takes a function of the script from the registry, pushes the arguments, uses
 * lua_call and copies the results. A call inside another call of the same machine spends from the outer call too. */
ScriptResult script_vm_enter(ScriptVm *vm, ScriptBudget budget, ScriptFunction function, void *data, char problem[SCRIPT_PROBLEM]);

/* The same with no budget, for the setup, for example to add a table of functions. The function must not call a script. */
ScriptResult script_vm_setup(ScriptVm *vm, ScriptFunction function, void *data, char problem[SCRIPT_PROBLEM]);

/* Compiles a text. Nothing of it runs. "function" gets the reference of the main function in the registry, for script_vm_start,
 * lua_rawgeti and luaL_unref. The name is for the messages, for example "client/main.lua". */
ScriptResult script_vm_load(ScriptVm *vm, const char *name, const char *text, size_t length, ScriptBudget budget, int *function,
                            char problem[SCRIPT_PROBLEM]);

/* Calls a function of the registry with no arguments. Its results are dropped. */
ScriptResult script_vm_start(ScriptVm *vm, int function, ScriptBudget budget, char problem[SCRIPT_PROBLEM]);

/* The state of Lua. Use it directly only for calls that cannot raise an error of Lua: outside script_vm_enter and script_vm_setup an
 * error ends the program. A function of a script that runs outside script_vm_enter stops at its first step. */
struct lua_State *script_vm_lua(ScriptVm *vm);

/* The machine of a state, also for the state of a coroutine. */
ScriptVm *script_vm_of(struct lua_State *state);
void *script_vm_user(const ScriptVm *vm);

/* For a function of the host with a loop: spends steps of the call that runs now. It raises an error of Lua when none are left. */
void script_vm_spend(struct lua_State *state, uint64_t steps);

/* The bytes that the script holds now, and the steps of the last call that ended. */
size_t script_vm_memory(const ScriptVm *vm);
int64_t script_vm_last_steps(const ScriptVm *vm);

#endif
