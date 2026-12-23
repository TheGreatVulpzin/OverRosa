/* The script machine of the mods. See script_vm.h. */
#include "script_vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

/* The machine looks at the clock once in this number of steps. A long function spends many steps, so it comes here sooner. */
#define STEPS_BETWEEN_CHECKS 256
/* New memory is work too: Lua fills it, and the collector reads it later. One step for this number of bytes. */
#define BYTES_FOR_A_STEP 128
/* A refusal of memory makes Lua run a full collection. Its cost: one step for this number of bytes that the script holds. */
#define HELD_BYTES_FOR_A_STEP 512
/* An error message needs a little memory after the budget ended. */
#define SMALL_BLOCK 512
/* A function of the script can call the host, and the host can call the script again. Lua counts the levels of a recursion for each
 * coroutine, so these two limits hold the stack of the program (see SCRIPT_STACK). */
#define MOST_CALLS_INSIDE 8
#define STACK_FOR_CALLS_INSIDE (128 * 1024)

#ifdef _MSC_VER
#include <intrin.h>
#define STACK_PLACE() ((uintptr_t)_AddressOfReturnAddress())
#else
#define STACK_PLACE() ((uintptr_t)__builtin_frame_address(0))
#endif

struct ScriptVm {
    lua_State *state;
    ScriptSetup setup;
    size_t used;
    int64_t left;        /* The steps of the call that the state of Lua does not have yet. */
    int64_t deadline;    /* Microseconds of the clock. 0: none. */
    int64_t last_steps;
    int depth;           /* More than 0 while a call runs. */
    uintptr_t stack;     /* The place in the stack of the program where the first call started. */
    int free_run;        /* A function of the host runs: no budget. */
    int over;            /* The budget of the call ended. */
};

/* ------------------------------------------------------------ memory and steps */

static int out_of_time(const ScriptVm *vm)
{
    return vm->deadline && vm->setup.clock(vm->setup.user) > vm->deadline;
}

/* Lua calls it when its steps end. It gives the next steps, or 0 to stop the script. */
static int more_steps(void *user, lua_Unsigned beyond)
{
    ScriptVm *vm = user;
    int64_t given;

    if (vm->free_run)
        return STEPS_BETWEEN_CHECKS;
    vm->left = (uint64_t)beyond < (uint64_t)vm->left ? vm->left - (int64_t)beyond : 0;
    if (vm->left > 0 && out_of_time(vm))
        vm->left = 0;
    if (!vm->left || !vm->depth) {
        vm->over = 1;
        return 0;
    }
    given = vm->left < STEPS_BETWEEN_CHECKS ? vm->left : STEPS_BETWEEN_CHECKS;
    vm->left -= given;
    return (int)given;
}

/* Takes steps for a block. It cannot raise an error, so the state stops at its next step. */
static int pay(ScriptVm *vm, size_t steps)
{
    int64_t in_state;

    if (!vm->depth || vm->free_run)
        return 1;
    if (vm->over)
        return 0;
    if ((uint64_t)steps < (uint64_t)vm->left) {
        vm->left -= (int64_t)steps;
        return 1;
    }
    in_state = lua_getwork(vm->state);
    if (vm->left + in_state > (int64_t)steps) {
        lua_setwork(vm->state, (int)(vm->left + in_state - (int64_t)steps));
        vm->left = 0;
        return 1;
    }
    vm->left = 0;
    vm->over = 1;
    lua_setwork(vm->state, 0);
    return 0;
}

static void *allocate(void *user, void *block, size_t old_size, size_t size)
{
    ScriptVm *vm = user;
    size_t old = block ? old_size : 0;   /* With no block, old_size is the kind of the object. */
    void *next;

    if (!size) {
        free(block);
        vm->used -= old;
        return NULL;
    }
    if (size > old) {
        if (size - old > vm->setup.memory - vm->used) {
            pay(vm, 1 + vm->used / HELD_BYTES_FOR_A_STEP);
            return NULL;
        }
        if (!pay(vm, (size - old) / BYTES_FOR_A_STEP) && size > SMALL_BLOCK)
            return NULL;
    }
    next = realloc(block, size);
    if (!next)
        return size <= old ? block : NULL;   /* Lua needs a smaller block to work. */
    vm->used = vm->used - old + size;
    return next;
}

/* ------------------------------------------------------------ the safe libraries */

static void take_away(lua_State *state, const char *table, const char *const *names)
{
    lua_getglobal(state, table);
    for (; *names; names++) {
        lua_pushnil(state);
        lua_setfield(state, -2, *names);
    }
    lua_pop(state, 1);
}

static void open_libraries(lua_State *state, void *data)
{
    static const luaL_Reg libraries[] = {
        { LUA_GNAME, luaopen_base }, { LUA_COLIBNAME, luaopen_coroutine }, { LUA_TABLIBNAME, luaopen_table },
        { LUA_STRLIBNAME, luaopen_string }, { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 },
    };
    /* A loader makes code from a text or reads a file. The others reach the console or the collector. */
    static const char *const base[] = { "load", "loadfile", "dofile", "print", "warn", "collectgarbage", NULL };
    static const char *const strings[] = { "dump", NULL };
    static const char *const coroutines[] = { "close", NULL };
    /* With no argument it gives a number that comes from an address. */
    static const char *const maths[] = { "randomseed", NULL };
    const ScriptVm *vm = data;
    size_t i;

    for (i = 0; i < sizeof libraries / sizeof libraries[0]; i++) {
        luaL_requiref(state, libraries[i].name, libraries[i].func, 1);
        lua_pop(state, 1);
    }
    lua_getglobal(state, LUA_MATHLIBNAME);
    lua_getfield(state, -1, "randomseed");
    lua_pushinteger(state, (lua_Integer)vm->setup.seed);
    lua_call(state, 1, 0);
    lua_pop(state, 1);
    take_away(state, LUA_GNAME, base);
    take_away(state, LUA_STRLIBNAME, strings);
    take_away(state, LUA_COLIBNAME, coroutines);
    take_away(state, LUA_MATHLIBNAME, maths);
    /* The table of the loaded modules has the libraries as they were made. It is only in the registry, but nothing needs it. */
    lua_pushnil(state);
    lua_setfield(state, LUA_REGISTRYINDEX, LUA_LOADED_TABLE);
}

/* ------------------------------------------------------------ problems */

static void clean_text(char out[SCRIPT_PROBLEM], const char *text)
{
    size_t i;

    if (!out)
        return;
    for (i = 0; i + 1 < SCRIPT_PROBLEM && text[i]; i++)
        out[i] = (unsigned char)text[i] < 32 || text[i] == 127 ? ' ' : text[i];
    out[i] = 0;
}

/* Takes the error from the stack and gives its result and its text. */
static ScriptResult take_error(ScriptVm *vm, int status, char problem[SCRIPT_PROBLEM])
{
    lua_State *state = vm->state;
    ScriptResult result = SCRIPT_ERROR;
    /* Only a text: lua_tostring on a number makes a new text, and that can raise an error. */
    const char *text = lua_type(state, -1) == LUA_TSTRING ? lua_tostring(state, -1) : "the error is not a text";

    if (vm->over) {
        result = SCRIPT_OVER_BUDGET;
        if (!strstr(text, "work limit"))
            text = "work limit";
    } else if (status == LUA_ERRMEM || !strcmp(text, "not enough memory")) {
        result = SCRIPT_NO_MEMORY;
    }
    clean_text(problem, text);
    lua_pop(state, 1);
    return result;
}

/* ------------------------------------------------------------ calls */

typedef struct {
    int64_t left, deadline, limit;
    int in_state, over;
} OuterCall;

typedef struct {
    ScriptFunction function;
    void *data;
} HostFunction;

static int run_host_function(lua_State *state)
{
    const HostFunction *host = lua_touserdata(state, 1);

    lua_settop(state, 0);
    host->function(state, host->data);
    return 0;
}

static ScriptResult protected_call(ScriptVm *vm, ScriptFunction function, void *data, char problem[SCRIPT_PROBLEM])
{
    HostFunction host;
    int status;

    host.function = function;
    host.data = data;
    if (!lua_checkstack(vm->state, 2)) {
        clean_text(problem, "stack overflow");
        return SCRIPT_NO_MEMORY;
    }
    /* These two calls need no memory. */
    lua_pushcfunction(vm->state, run_host_function);
    lua_pushlightuserdata(vm->state, &host);
    status = lua_pcall(vm->state, 1, 0, 0);
    return status == LUA_OK ? SCRIPT_OK : take_error(vm, status, problem);
}

static void begin(ScriptVm *vm, ScriptBudget budget, OuterCall *outer)
{
    int64_t now;

    outer->left = vm->left;
    outer->deadline = vm->deadline;
    outer->over = vm->over;
    outer->in_state = lua_getwork(vm->state);
    outer->limit = budget.steps > 0 ? budget.steps : 0;
    if (vm->depth && outer->limit > outer->left + outer->in_state)
        outer->limit = outer->left + outer->in_state;
    if (vm->setup.clock && budget.microseconds > 0) {
        now = vm->setup.clock(vm->setup.user);
        if (!vm->deadline || now + budget.microseconds < vm->deadline)
            vm->deadline = now + budget.microseconds;
    }
    vm->left = outer->limit;
    vm->over = 0;
    vm->depth++;
    /* The first step asks for more steps, so the clock and the limit work from the start. */
    lua_setwork(vm->state, 0);
}

static void end(ScriptVm *vm, const OuterCall *outer)
{
    int64_t spent = vm->over ? outer->limit : outer->limit - vm->left - lua_getwork(vm->state);
    int64_t rest = outer->left + outer->in_state - spent;

    vm->last_steps = spent;
    vm->deadline = outer->deadline;
    vm->over = outer->over;
    /* The outer call pays. Its steps go back to the count of the machine, and the state asks for them at its next step. */
    vm->left = --vm->depth && rest > 0 ? rest : 0;
    lua_setwork(vm->state, 0);
}

static size_t stack_used(const ScriptVm *vm)
{
    uintptr_t place = STACK_PLACE();

    return place < vm->stack ? vm->stack - place : place - vm->stack;
}

ScriptResult script_vm_enter(ScriptVm *vm, ScriptBudget budget, ScriptFunction function, void *data, char problem[SCRIPT_PROBLEM])
{
    OuterCall outer;
    ScriptResult result;

    clean_text(problem, "");
    if (!vm->depth)
        vm->stack = STACK_PLACE();
    if (vm->depth >= MOST_CALLS_INSIDE || stack_used(vm) > STACK_FOR_CALLS_INSIDE) {
        clean_text(problem, "too many calls inside each other");
        return SCRIPT_ERROR;
    }
    begin(vm, budget, &outer);
    result = protected_call(vm, function, data, problem);
    end(vm, &outer);
    return result;
}

ScriptResult script_vm_setup(ScriptVm *vm, ScriptFunction function, void *data, char problem[SCRIPT_PROBLEM])
{
    ScriptResult result;
    int work = lua_getwork(vm->state);

    clean_text(problem, "");
    vm->free_run++;
    result = protected_call(vm, function, data, problem);
    vm->free_run--;
    lua_setwork(vm->state, work);
    return result;
}

typedef struct {
    const char *name, *text;
    size_t length;
    int function;
} Source;

static void compile(lua_State *state, void *data)
{
    Source *source = data;
    const char *name = lua_pushfstring(state, "@%s", source->name);

    if (luaL_loadbufferx(state, source->text, source->length, name, "t") != LUA_OK)
        lua_error(state);
    source->function = luaL_ref(state, LUA_REGISTRYINDEX);
}

ScriptResult script_vm_load(ScriptVm *vm, const char *name, const char *text, size_t length, ScriptBudget budget, int *function,
                            char problem[SCRIPT_PROBLEM])
{
    Source source;
    ScriptResult result;

    *function = LUA_NOREF;
    if (!length || length > vm->setup.source) {
        clean_text(problem, length ? "the script is too long" : "the script is empty");
        return SCRIPT_REFUSED;
    }
    if (text[0] == LUA_SIGNATURE[0]) {
        clean_text(problem, "a script must be a text");
        return SCRIPT_REFUSED;
    }
    source.name = name;
    source.text = text;
    source.length = length;
    source.function = LUA_NOREF;
    result = script_vm_enter(vm, budget, compile, &source, problem);
    if (result == SCRIPT_OK)
        *function = source.function;
    return result;
}

static void start(lua_State *state, void *data)
{
    lua_rawgeti(state, LUA_REGISTRYINDEX, *(const int *)data);
    lua_call(state, 0, 0);
}

ScriptResult script_vm_start(ScriptVm *vm, int function, ScriptBudget budget, char problem[SCRIPT_PROBLEM])
{
    return script_vm_enter(vm, budget, start, &function, problem);
}

void script_vm_spend(lua_State *state, uint64_t steps)
{
    lua_spendwork(state, (lua_Unsigned)steps);
}

/* ------------------------------------------------------------ open and close */

ScriptVm *script_vm_open(const ScriptSetup *setup)
{
    ScriptVm *vm = calloc(1, sizeof *vm);

    if (!vm)
        return NULL;
    vm->setup = *setup;
    vm->state = lua_newstate(allocate, vm, setup->seed);
    if (!vm->state) {
        free(vm);
        return NULL;
    }
    *(ScriptVm **)lua_getextraspace(vm->state) = vm;
    lua_setworkf(vm->state, more_steps, vm);
    lua_setwork(vm->state, 0);
    if (script_vm_setup(vm, open_libraries, vm, NULL) != SCRIPT_OK) {
        script_vm_close(vm);
        return NULL;
    }
    return vm;
}

void script_vm_close(ScriptVm *vm)
{
    if (!vm)
        return;
    lua_close(vm->state);
    free(vm);
}

lua_State *script_vm_lua(ScriptVm *vm)
{
    return vm->state;
}

ScriptVm *script_vm_of(lua_State *state)
{
    return *(ScriptVm **)lua_getextraspace(state);
}

void *script_vm_user(const ScriptVm *vm)
{
    return vm->setup.user;
}

size_t script_vm_memory(const ScriptVm *vm)
{
    return vm->used;
}

int64_t script_vm_last_steps(const ScriptVm *vm)
{
    return vm->last_steps;
}
