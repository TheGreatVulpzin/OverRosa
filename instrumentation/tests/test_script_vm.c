/* Test of the script machine of src/script/script_vm.c with the Lua of third_party/lua. It needs no game file, so another project that
 * takes the machine (SubVulpes) can run it too.
 *
 * Usage: test_script_vm            all the checks
 *        test_script_vm slow       also prints the time of each hostile script
 *        test_script_vm slow 200   the same with a stack of 200 KB
 *
 * The hostile scripts run with no clock: only the steps stop them. So the time that this test prints is the worst case of the count. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

/* The machine is part of this file, so the test can count its blocks. */
static long blocks;

static void *counted_calloc(size_t count, size_t size)
{
    void *block = calloc(count, size);

    blocks += block != NULL;
    return block;
}

static void *counted_realloc(void *old, size_t size)
{
    void *block = realloc(old, size);

    blocks += block && !old;
    return block;
}

static void counted_free(void *block)
{
    blocks -= block != NULL;
    free(block);
}

#define calloc counted_calloc
#define realloc counted_realloc
#define free counted_free
#include "script_vm.c"
#undef calloc
#undef realloc
#undef free

#define MEGABYTE (1024u * 1024u)
/* The most time for one hostile script. The usual time is under 1.5 seconds on a slow PC. A sanitizer needs more. */
#ifndef MOST_SECONDS
#define MOST_SECONDS 8.0
#endif

/* A build with no optimization or with a sanitizer needs a larger stack. */
#ifndef TEST_STACK
#define TEST_STACK SCRIPT_STACK
#endif

static int checks, failures;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

static ScriptVm *open_machine(size_t memory, ScriptClock clock_function)
{
    ScriptSetup setup = { 0 };

    setup.memory = memory;
    setup.source = 256 * 1024;
    setup.seed = 12345;
    setup.clock = clock_function;
    return script_vm_open(&setup);
}

/* Loads a text and runs it. */
static ScriptResult run_text(ScriptVm *vm, const char *text, int64_t steps, char problem[SCRIPT_PROBLEM])
{
    ScriptBudget budget = { 0 };
    ScriptResult result;
    int function;

    budget.steps = steps;
    result = script_vm_load(vm, "test.lua", text, strlen(text), budget, &function, problem);
    if (result == SCRIPT_OK)
        result = script_vm_start(vm, function, budget, problem);
    return result;
}

/* ------------------------------------------------------------ the language still works */

static const struct { const char *name, *text; } good[] = {
    { "integers of 64 bits", "assert(0x7fffffffffffffff == math.maxinteger and math.maxinteger + 1 == math.mininteger and 7 // 2 == 3)" },
    /* The count ends at the entry of one of these calls. The arguments must stay. */
    { "a function with any arguments",
      "local function f(...) local a, b, c = ... return select('#', ...), a, b, c end\n"
      "for i = 1, 5000 do local n, a, b, c = f(i, nil, 'x', nil) assert(n == 4 and a == i and b == nil and c == 'x') end" },
    { "a tail call",
      "local function f(n, ...) if n == 0 then return ... end return f(n - 1, ...) end\n"
      "for i = 1, 20 do local a, b = f(500, i, 'y') assert(a == i and b == 'y') end" },
    { "loops",
      "local n = 0 for i = 1, 3000 do n = n + 1 end for x = 0, 1, 0.001 do n = n + 1 end local i = 0 while i < 3000 do i = i + 1 end\n"
      "repeat i = i - 1 until i == 0 for _, v in ipairs({1, 2, 3}) do n = n + v end goto done do n = 0 end ::done:: assert(n > 4000 and i == 0)" },
    { "a coroutine",
      "local c = coroutine.wrap(function(a) for i = 1, 2000 do a = a + coroutine.yield(a) end return 'end' end)\n"
      "local x = c(1) for i = 1, 1999 do x = c(1) end assert(x == 2000 and c(1) == 'end')" },
    { "tables",
      "local t = {} for i = 1, 500 do t[i] = (i * 7919) % 501 end table.sort(t) for i = 2, 500 do assert(t[i - 1] <= t[i]) end\n"
      "table.insert(t, 1, -1) assert(t[1] == -1 and #t == 501 and table.remove(t, 1) == -1 and #t == 500)\n"
      "local u = table.move(t, 1, 500, 1, {}) assert(#u == 500 and select('#', table.unpack(u)) == 500 and table.concat({1, 2, 3}, ',') == '1,2,3')" },
    { "texts",
      "assert(('hello world'):find('wor', 1, true) == 7 and ('a,b,,c'):gsub(',', ';') == 'a;b;;c' and ('key = value'):match('^(%w+)%s*=%s*(%w+)$') == 'key')\n"
      "assert(('f(a(b)c)d'):match('%b()') == '(a(b)c)' and ('x'):rep(3, '-') == 'x-x-x' and ('%5.2f|%d|%s'):format(3.14159, 42, 'z') == ' 3.14|42|z')\n"
      "local n = 0 for w in ('one two three'):gmatch('%a+') do n = n + 1 end assert(n == 3 and string.unpack('<i4', string.pack('<i4', -5)) == -5)\n"
      "assert(utf8.len('h\\u{e9}llo') == 5 and utf8.offset('h\\u{e9}llo', 3) == 4 and tonumber('0x10') == 16 and tonumber(' 12 ') == 12 and tonumber('zz', 36) == 1295)" },
    { "long texts as keys", "local a, t = ('k'):rep(5000), {} t[a .. 'x'] = 1 t[a .. 'y'] = 2 assert(t[a .. 'x'] == 1 and t[a .. 'y'] == 2 and t[a .. 'z'] == nil and a .. 'x' == a .. 'x')" },
    { "a weak table", "local t = setmetatable({}, {__mode = 'k'}) for i = 1, 5000 do t[{}] = i end local n = 0 for _ in pairs(t) do n = n + 1 end assert(n < 5000)" },
    { "a value to close", "local log = '' do local a <close> = setmetatable({}, {__close = function() log = log .. 'a' end}) end assert(log == 'a')" },
    { "an error that the script catches", "local ok, text = pcall(error, {code = 5}) assert(not ok and text.code == 5) assert(select(2, xpcall(error, function(e) return e .. '!' end, 'x')) == 'x!')" },
    /* Faults of Lua 5.5.1 that third_party/lua/patches/1-fixes.patch corrects. */
    { "a loop to a limit that is not a number", "for i = 1, 0/0, -1 do error('ran') end for i = 1.0, 0/0, -1 do error('ran') end" },
    { "minus zero", "local z = -0.0 assert(1 / (z - 0) < 0)" },
    { "random numbers", "for i = 1, 100 do local r = math.random(1, 6) assert(r >= 1 and r <= 6) end" },
};

/* What a script must not have. */
static const char *const absent[] = {
    "load", "loadstring", "loadfile", "dofile", "require", "print", "warn", "collectgarbage", "debug", "io", "os", "package",
    "string.dump", "coroutine.close", "math.randomseed",
};

static void check_language(void)
{
    char problem[SCRIPT_PROBLEM], text[256], what[256];
    size_t i;

    for (i = 0; i < sizeof good / sizeof good[0]; i++) {
        ScriptVm *vm = open_machine(8 * MEGABYTE, NULL);
        ScriptResult result = run_text(vm, good[i].text, 1000000, problem);

        snprintf(what, sizeof what, "%s: %s", good[i].name, problem);
        check(what, result == SCRIPT_OK);
        script_vm_close(vm);
    }
    for (i = 0; i < sizeof absent / sizeof absent[0]; i++) {
        ScriptVm *vm = open_machine(MEGABYTE, NULL);

        snprintf(text, sizeof text, "assert(%s == nil)", absent[i]);
        snprintf(what, sizeof what, "a script has no %s", absent[i]);
        check(what, run_text(vm, text, 1000, problem) == SCRIPT_OK);
        script_vm_close(vm);
    }
}

static void check_no_address(void)
{
    static const char *const texts[] = {
        "assert(tostring({}) == 'table' and tostring(tostring) == 'function' and tostring(coroutine.create(function() end)) == 'thread')",
        "assert(not pcall(string.format, '%p', {}))",
        "local ok, text = pcall(function() return {} .. 'x' end) assert(not text:find('0x'))",
    };
    char problem[SCRIPT_PROBLEM];
    size_t i;

    for (i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        ScriptVm *vm = open_machine(MEGABYTE, NULL);

        check("a text shows no address of the memory", run_text(vm, texts[i], 10000, problem) == SCRIPT_OK);
        script_vm_close(vm);
    }
}

/* ------------------------------------------------------------ hostile scripts */

static const struct { const char *name, *text; } hostile[] = {
    { "loop", "while true do end" },
    { "loop with goto", "::a:: goto a" },
    { "loop of floats", "for x = 0, 1, 1e-300 do end" },
    { "loop over a table that has no end", "for k in function() return 1 end do end" },
    { "loop of pcall", "while true do pcall(function() while true do end end) end" },
    { "loop of coroutines", "while true do coroutine.wrap(function() while true do end end)() end" },
    { "tail call", "local function f() return f() end f()" },
    { "pattern with many ways", "string.find(('a'):rep(30), ('a?'):rep(30) .. ('a'):rep(30)) while true do end" },
    { "pattern with a far end", "local s = ('a'):rep(300000) while true do string.find(s, '.-b') end" },
    { "pattern with a set", "local s, p = ('a'):rep(3000), '[' .. ('b'):rep(100000) .. ']' while true do s:find(p) end" },
    { "pattern with a balance", "local s = ('('):rep(300000) while true do s:find('%b()') end" },
    { "plain search", "local s, p = ('a'):rep(2e6), ('a'):rep(1e6) .. 'b' while true do s:find(p, 1, true) end" },
    { "search for special characters", "local p = ('a'):rep(3e6) while true do (''):find(p) end" },
    { "sort", "local t = {} for i = 1, 20000 do t[i] = i % 7 end while true do table.sort(t) end" },
    { "sort with a bad order", "local t = {} for i = 1, 20000 do t[i] = i % 7 end while true do pcall(table.sort, t, function() return true end) end" },
    { "concat of texts", "local t = {} for i = 1, 1000 do t[i] = ('x'):rep(1000) end while true do local s = table.concat(t) end" },
    { "concat of empty texts", "local t = {} for i = 1, 50000 do t[i] = '' end while true do table.concat(t) end" },
    { "move of nothing", "local t = {} while true do table.move(t, 1, 1e9, 2) end" },
    { "move", "local t = {} for i = 1, 100000 do t[i] = i end while true do table.move(t, 1, 100000, 2) end" },
    { "insert at the start", "local t = {} for i = 1, 100000 do t[i] = i end while true do table.insert(t, 1, 0) t[#t] = nil end" },
    { "remove from the start", "local t = {} for i = 1, 100000 do t[i] = i end while true do table.remove(t, 1) t[#t + 1] = 0 end" },
    { "unpack", "local t = {} for i = 1, 90000 do t[i] = i end while true do table.unpack(t) end" },
    { "unpack of too much", "while true do pcall(table.unpack, {}, 1, 1e7) end" },
    { "many arguments", "local function f(...) return ... end local function g(...) while true do f(...) end end local t = {} for i = 1, 30000 do t[i] = i end g(table.unpack(t))" },
    { "next over empty places", "local t = {} for i = 1, 200000 do t[i] = i end for i = 1, 200000 do t[i] = nil end while true do next(t) end" },
    { "upper", "local s = ('a'):rep(1.5e6) while true do s:upper() end" },
    { "length of UTF-8", "local s = ('a'):rep(3e6) while true do utf8.len(s) end" },
    { "offset of UTF-8", "local s = ('a'):rep(3e6) while true do utf8.offset(s, 3e6) end" },
    { "codes of UTF-8", "local s = 'a' .. ('\\x80'):rep(3e6) local f = utf8.codes('a') while true do pcall(f, s, 1) end" },
    { "compare", "local a = ('a'):rep(1.5e6) local b = a .. 'b' a = a .. 'c' local x while true do x = a < b end" },
    { "equal texts", "local a = ('a'):rep(2e6) local b = a .. 'b' a = a .. 'b' local x while true do x = a == b end" },
    { "long key", "local a, t = ('a'):rep(2e6), {} local b = a .. 'b' a = a .. 'b' t[a] = 1 local x while true do x = t[b] end" },
    { "long keys that are almost equal",
      "local k = ('a'):rep(2e6) local a, b = k .. 'x', k .. 'y' k = nil local t = {} for i = 1, 1500 do t = setmetatable({[a] = 1}, {__index = t}) end local x while true do x = t[b] end" },
    { "number with many spaces", "local s = (' '):rep(3e6) .. '1' while true do tonumber(s) end" },
    { "number with a base", "local s = (' '):rep(3e6) .. '1' while true do tonumber(s, 10) end" },
    { "arithmetic of texts", "local s = (' '):rep(3e6) .. '1' while true do pcall(function() return s + 1 end) end" },
    { "text that is too long", "while true do pcall(string.rep, 'x', 1e9) end" },
    { "text of many small parts", "while true do ('x'):rep(3e6) end" },
    { "format of a pack", "local f = (' '):rep(3e6) while true do string.packsize(f) end" },
    { "format of a number", "while true do pcall(string.pack, '!16 i16', 1) string.format('%99.99f', 1e308) end" },
    { "memory", "local t = {} while true do t[#t + 1] = ('x'):rep(1000) .. #t end" },
    { "memory with pcall", "local t = {} while true do pcall(function() while true do t[#t + 1] = ('x'):rep(1000) .. #t end end) end" },
    { "full memory and small garbage", "local t = {} pcall(function() while true do t[#t + 1] = {} end end) for i = 1, 200 do t[#t] = nil end while true do local a = {} end" },
    { "recursion", "local function f() return f() + 1 end while true do pcall(f) end" },
    { "recursion in gsub", "local function f(s) return (s:gsub('.', f)) end while true do pcall(f, 'a') end" },
    { "recursion in tostring", "local t t = setmetatable({}, {__tostring = function() return tostring(t) end}) while true do pcall(tostring, t) end" },
    { "recursion in a handler", "local function h() error('x') end while true do xpcall(error, h) end" },
    { "recursion of coroutines", "local function f() coroutine.wrap(f)() end while true do pcall(f) end" },
    { "chain of tables", "local t = {} for i = 1, 1e5 do t = setmetatable({}, {__index = t}) end while true do pcall(function() return t.x end) end" },
    { "chain of weak keys in any order",
      "local n, keep, k, o, m = 12000, {}, {}, {}, {__mode = 'k'} for i = 1, n + 1 do k[i] = {} o[i] = i end root = k[1]\n"
      "for i = n, 2, -1 do local j = i * 7919 % (i - 1) + 1 o[i], o[j] = o[j], o[i] end\n"
      "for x = 1, n do local i = o[x] keep[x] = setmetatable({[k[i]] = k[i + 1]}, m) end k = nil o = nil while true do local a = {{}} end" },
    { "a value to close that has no end", "local t <close> = setmetatable({}, {__close = function() while true do end end}) error('x')" },
    { "gsub", "local s = ('a'):rep(300000) while true do s:gsub('a', 'b') end" },
};

static void check_hostile(int print_times)
{
    char problem[SCRIPT_PROBLEM], what[256];
    const char *slowest = "";
    double most = 0;
    size_t i;

    for (i = 0; i < sizeof hostile / sizeof hostile[0]; i++) {
        ScriptVm *vm = open_machine(8 * MEGABYTE, NULL);
        clock_t before = clock();
        ScriptResult result = run_text(vm, hostile[i].text, 1000000, problem);
        double seconds;

        script_vm_close(vm);
        seconds = (double)(clock() - before) / CLOCKS_PER_SEC;
        if (seconds > most) {
            most = seconds;
            slowest = hostile[i].name;
        }
        if (print_times)
            printf("%6.0f ms  %-36s %d %s\n", seconds * 1000, hostile[i].name, (int)result, problem);
        snprintf(what, sizeof what, "hostile script stops at its budget: %s (%d %s)", hostile[i].name, (int)result, problem);
        check(what, result == SCRIPT_OVER_BUDGET && strstr(problem, "work limit"));
        snprintf(what, sizeof what, "hostile script stops in time: %s (%.1f s)", hostile[i].name, seconds);
        check(what, seconds < MOST_SECONDS);
        snprintf(what, sizeof what, "hostile script leaves no memory: %s (%ld blocks)", hostile[i].name, blocks);
        check(what, blocks == 0);
        blocks = 0;
    }
    printf("%u hostile scripts, the slowest took %.2f s (%s)\n", (unsigned)(sizeof hostile / sizeof hostile[0]), most, slowest);
}

/* Sources that are hard for the compiler. */
static void check_hard_sources(int print_times)
{
    static const struct { const char *name, *head, *unit, *tail; } sources[] = {
        { "elseif chain", "local x if x then ", "elseif x then ", "end" },
        { "brackets", "local a = ", "(", "" },
        { "tables", "local a = ", "{", "" },
        { "functions", "local a = ", "function() return ", "" },
        { "and chain", "local a = 1 local b = a", " and a", "" },
        { "concat chain", "local a = 'x'", "..'x'", "" },
        { "goto to one place", "", "goto a ", "::a::" },
        { "open blocks", "", "do ", "" },
        { "statements", "local a = 1 ", "a = a + 1 ", "" },
        { "globals", "", "a=b ", "" },
        { "number with no end", "local a = 1", "1", "" },
        { "one open text", "local a = '", "x", "" },
    };
    ScriptVm *vm;
    ScriptBudget budget = { 0 };
    char problem[SCRIPT_PROBLEM], what[128], *text = malloc(256 * 1024);
    size_t i, length, size = 256 * 1024 - 64;

    if (!text)
        exit(1);
    budget.steps = 1000000;
    for (i = 0; i < sizeof sources / sizeof sources[0]; i++) {
        clock_t before = clock();
        double seconds;
        int function;
        ScriptResult result;

        length = (size_t)snprintf(text, size, "%s", sources[i].head);
        while (length < size) {
            memcpy(text + length, sources[i].unit, strlen(sources[i].unit));
            length += strlen(sources[i].unit);
        }
        memcpy(text + length, sources[i].tail, strlen(sources[i].tail));
        length += strlen(sources[i].tail);
        vm = open_machine(8 * MEGABYTE, NULL);
        result = script_vm_load(vm, "hard.lua", text, length, budget, &function, problem);
        seconds = (double)(clock() - before) / CLOCKS_PER_SEC;
        if (print_times)
            printf("%6.0f ms  source: %-28s %d %s\n", seconds * 1000, sources[i].name, (int)result, problem);
        snprintf(what, sizeof what, "the compiler ends in time: %s (%.1f s)", sources[i].name, seconds);
        check(what, seconds < MOST_SECONDS);
        check("a source that fails gives no function", result == SCRIPT_OK || function == LUA_NOREF);
        script_vm_close(vm);
        check("the compiler leaves no memory", blocks == 0);
    }
    free(text);
}

/* ------------------------------------------------------------ the calls of the host */

static int64_t fake_time;

static int64_t fake_clock(void *user)
{
    (void)user;
    return fake_time += 100;
}

static int emit(lua_State *state);

static void add_emit(lua_State *state, void *data)
{
    (void)data;
    lua_pushcfunction(state, emit);
    lua_setglobal(state, "emit");
}

typedef struct {
    int value, answer;
} Question;

static void ask(lua_State *state, void *data)
{
    Question *question = data;

    lua_getglobal(state, "handler");
    lua_pushinteger(state, question->value);
    lua_call(state, 1, 1);
    question->answer = (int)lua_tointeger(state, -1);
}

static ScriptResult last_inside;

/* A function of the host that calls the script again. */
static int emit(lua_State *state)
{
    Question question;
    ScriptBudget budget = { 100000, 0 };
    char problem[SCRIPT_PROBLEM];

    question.value = (int)luaL_checkinteger(state, 1);
    question.answer = 0;
    last_inside = script_vm_enter(script_vm_of(state), budget, ask, &question, problem);
    lua_pushinteger(state, question.answer);
    return 1;
}

static void raise_error(lua_State *state, void *data)
{
    (void)data;
    luaL_error(state, "from the\nhost");
}

static void push_long_text(lua_State *state, void *data)
{
    luaL_Buffer buffer;

    (void)data;
    luaL_buffinitsize(state, &buffer, 4 * MEGABYTE);
    luaL_pushresultsize(&buffer, 0);
}

static void check_host(void)
{
    ScriptVm *vm = open_machine(MEGABYTE, NULL);
    char problem[SCRIPT_PROBLEM];
    ScriptBudget budget = { 10000, 0 };
    Question question = { 20, 0 };
    int64_t steps;
    int function, i;

    check("a machine with no script is small", script_vm_memory(vm) < 40 * 1024);
    check("setup", script_vm_setup(vm, add_emit, NULL, problem) == SCRIPT_OK);
    check("a handler", run_text(vm, "function handler(x) return x * 2 end", 1000, problem) == SCRIPT_OK);
    check("a call with an argument and a result", script_vm_enter(vm, budget, ask, &question, problem) == SCRIPT_OK && question.answer == 40);
    check("a call inside a call", run_text(vm, "assert(emit(4) == 8)", 1000, problem) == SCRIPT_OK && last_inside == SCRIPT_OK);
    check("a call inside a call in a coroutine", run_text(vm, "assert(coroutine.wrap(function() return emit(4) end)() == 8)", 1000, problem) == SCRIPT_OK);
    check("the inner call has its own budget", run_text(vm, "function handler() while true do end end assert(emit(1) == 0) return 1", 500000, problem) == SCRIPT_OK
          && last_inside == SCRIPT_OVER_BUDGET);
    check("the outer call pays for the inner calls", run_text(vm, "for i = 1, 100 do emit(1) end", 500000, problem) == SCRIPT_OVER_BUDGET);
    check("calls inside each other have a limit", run_text(vm, "function handler(x) return emit(x) + 1 end last = emit(1)", 100000, problem) == SCRIPT_OK
          && run_text(vm, "assert(last < 10)", 1000, problem) == SCRIPT_OK);

    /* Each level goes deep in a coroutine of its own before it calls the host again. */
    for (i = 10; i < 200; i += 10) {
        char text[512];

        snprintf(text, sizeof text,
                 "local function deep(n) if n == 0 then return tostring(emit(1)) end return (('a'):gsub('.', function() return deep(n - 1) end)) end\n"
                 "function handler() calls = (calls or 0) + 1 return coroutine.wrap(function() pcall(deep, %d) return 1 end)() end emit(1)", i);
        check("a deep recursion through the host ends", run_text(vm, text, 1000000, problem) == SCRIPT_OK);
    }
    check("an error of the host comes back", script_vm_enter(vm, budget, raise_error, NULL, problem) == SCRIPT_ERROR && !strcmp(problem, "from the host"));
    check("no memory in the host comes back", script_vm_setup(vm, push_long_text, NULL, problem) == SCRIPT_NO_MEMORY);
    check("an error has the file and the line", run_text(vm, "\nerror('bad')", 1000, problem) == SCRIPT_ERROR && !strcmp(problem, "test.lua:2: bad"));
    check("an error with no text", run_text(vm, "error({})", 1000, problem) == SCRIPT_ERROR && !strcmp(problem, "the error is not a text"));
    check("no finalizer for a table", run_text(vm, "setmetatable({}, {__gc = function() end})", 1000, problem) == SCRIPT_ERROR && strstr(problem, "__gc"));
    check("a finalizer that comes later does not run",
          run_text(vm, "local m = {} for i = 1, 500 do setmetatable({}, m) end m.__gc = function() ran = true end for i = 1, 20000 do local t = {} end assert(not ran)", 100000,
                   problem) == SCRIPT_OK);

    check("bytecode is refused", script_vm_load(vm, "x", "\x1bLua", 4, budget, &function, problem) == SCRIPT_REFUSED && function == LUA_NOREF);
    check("an empty script is refused", script_vm_load(vm, "x", "", 0, budget, &function, problem) == SCRIPT_REFUSED);
    check("a long script is refused", script_vm_load(vm, "x", "return", 256 * 1024 + 1, budget, &function, problem) == SCRIPT_REFUSED);
    check("an error of the grammar", script_vm_load(vm, "dir/a.lua", "x =", 3, budget, &function, problem) == SCRIPT_ERROR && !strncmp(problem, "dir/a.lua:1:", 12));

    check("a script after an error still runs", run_text(vm, "return 1", 1000, problem) == SCRIPT_OK);
    check("steps are counted", run_text(vm, "for i = 1, 1000 do end", 100000, problem) == SCRIPT_OK
          && script_vm_last_steps(vm) >= 1000 && script_vm_last_steps(vm) < 1100);
    steps = 0;
    for (i = 0; i < 3; i++) {
        ScriptVm *same = open_machine(MEGABYTE, NULL);

        run_text(same, "local t = {} for i = 1, 3000 do t['k' .. i] = {i} end table.sort({5, 3, 1}) ('x'):rep(500):gsub('x', 'yy')", 1000000, problem);
        check("the same script takes the same steps", !steps || steps == script_vm_last_steps(same));
        steps = script_vm_last_steps(same);
        script_vm_close(same);
    }
    script_vm_close(vm);

    vm = open_machine(MEGABYTE, fake_clock);
    budget.steps = 1000000000;
    budget.microseconds = 1000;
    check("the clock stops a script", script_vm_load(vm, "x", "while true do end", 17, budget, &function, problem) == SCRIPT_OK
          && script_vm_start(vm, function, budget, problem) == SCRIPT_OVER_BUDGET && script_vm_last_steps(vm) >= 0);
    script_vm_close(vm);

    vm = open_machine(MEGABYTE, NULL);
    check("the memory limit is an error of its own", run_text(vm, "return ('x'):rep(2 ^ 21)", 1000000, problem) == SCRIPT_NO_MEMORY);
    script_vm_close(vm);
    check("a machine needs memory", open_machine(1024, NULL) == NULL);
    check("the host leaves no memory", blocks == 0);
}

/* The memory ends at each possible place. No place crashes, and no block stays. */
static void check_no_memory(void)
{
    static const char text[] =
        "local t = {} for i = 1, 40 do t[i] = ('x'):rep(i * 20) .. i end local s = table.concat(t, ',') local n = 0\n"
        "for w in s:gmatch('%d+') do n = n + #w end pcall(error, 'x') local c = coroutine.wrap(function(...) coroutine.yield(...) end) c(1, 2, 3)\n"
        "local m = setmetatable({}, {__index = function(_, k) return k .. 'v' end}) assert(m.a == 'av') s:gsub('x', {x = 'y'}) return string.format('%q', s)";
    char problem[SCRIPT_PROBLEM];
    size_t memory;
    int ok = 0, opened = 0;

    for (memory = 1024; memory < 120 * 1024; memory += 97) {
        ScriptVm *vm = open_machine(memory, NULL);

        if (!vm)
            continue;
        opened++;
        ok += run_text(vm, text, 1000000, problem) == SCRIPT_OK;
        script_vm_close(vm);
        if (blocks) {
            check("no block stays when the memory ends", 0);
            break;
        }
    }
    check("with little memory the machine opens and the script fails, with more it works", opened > ok && ok > 0);
}

static int print_times;

static void run_checks(void)
{
    check_language();
    check_no_address();
    check_host();
    check_no_memory();
    check_hostile(print_times);
    check_hard_sources(print_times);
}

#ifdef _WIN32
static DWORD WINAPI thread_main(LPVOID data)
{
    (void)data;
    run_checks();
    return 0;
}
#endif

/* The checks run in a thread with the small stack that script_vm.h promises to need, so a recursion that uses more stops the test. */
int main(int argc, char **argv)
{
    int stack = argc > 2 ? atoi(argv[2]) * 1024 : TEST_STACK;

    print_times = argc > 1 && !strcmp(argv[1], "slow");
    setvbuf(stdout, NULL, _IONBF, 0);
#ifdef _WIN32
    {
        HANDLE thread = CreateThread(NULL, (SIZE_T)stack, thread_main, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);

        if (!thread)
            return 1;
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
#else
    (void)stack;
    run_checks();
#endif
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
