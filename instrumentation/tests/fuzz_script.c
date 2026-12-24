/* The fuzzer of the script machine: the compiler and the interpreter of Lua with the changes of OverRosa (libFuzzer with
 * AddressSanitizer). Build and run it with tools/overfuzz.py. The first byte picks the memory limit, so the memory ends at many
 * places. The rest is the text of a script. The seeds are the scripts of test_script_vm.c. */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef GUARD_ALLOC
/* tools/fuzz_local.py has a guarded malloc and free. The size of a block is in front of it. */
static void *guarded_realloc(void *old, size_t size)
{
    void *block = malloc(size);
    size_t old_size;

    if (block && old) {
        memcpy(&old_size, (char *)old - sizeof old_size, sizeof old_size);
        memcpy(block, old, old_size < size ? old_size : size);
        free(old);
    }
    return block;
}
#define realloc guarded_realloc
#endif

#include "../../src/script/script_vm.c"

#define STEPS 20000

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    ScriptSetup setup = { 0 };
    ScriptBudget budget = { STEPS, 0 };
    ScriptResult result;
    ScriptVm *vm;
    char problem[SCRIPT_PROBLEM];
    int function;

    if (size < 2)
        return 0;
    setup.memory = 24 * 1024 + (size_t)data[0] * 4096;
    setup.source = 64 * 1024;
    setup.seed = 1;
    vm = script_vm_open(&setup);
    if (!vm)
        return 0;
    result = script_vm_load(vm, "fuzz.lua", (const char *)data + 1, size - 1, budget, &function, problem);
    if ((result == SCRIPT_OK) == (function == LUA_NOREF))
        abort();
    if (result == SCRIPT_OK)
        script_vm_start(vm, function, budget, problem);
    /* The count never goes past the budget, and the memory never past its limit. */
    if (script_vm_last_steps(vm) > STEPS || script_vm_memory(vm) > setup.memory || memchr(problem, 0, sizeof problem) == NULL)
        abort();
    script_vm_close(vm);
    return 0;
}
