/* Test of the effect records and the effect catalog. It needs no game file and no window. */
#include <stdio.h>
#include <string.h>

#include "effect_catalog.h"
#include "item_catalog.h"

static int failures, checks;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

/* The start of a section with the name "a". */
#define A "[a]\ntype=effect\n"

static EffectRecord records[4];
static ModParse parse;
static ModIssue issues[4];

static int read_text(const char *text)
{
    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = 4;
    parse.issues = issues;
    parse.max_issues = 4;
    return mod_records_parse(&mod_type_effect, &parse, text, strlen(text));
}

static void test_defaults(void)
{
    check("a picture is read", read_text("[puff]\ntype=effect\ntexture=smoke\nsize=0.5\n") == 1);
    check("a picture has no gravity and keeps its size", records[0].gravity == 0.0f && records[0].end_size == 0.5f && records[0].count == 1 &&
                                                              records[0].glow == 1 && records[0].follow == 1 && records[0].sound_volume == 1.0f);
    check("a piece has gravity",
          read_text("[cap]\ntype=effect\nmodel=cap\ntexture=pink\nland_effect=tick\nvelocity=0.02, 0.03, 0\n") == 1 && records[0].gravity == 1.0f &&
              strcmp(records[0].land_effect, "tick") == 0 && records[0].velocity[1] == 0.03f);
    check("a piece can have no gravity", read_text("[cap]\ntype=effect\nmodel=cap\ngravity=0\n") == 1 && records[0].gravity == 0.0f);
    check("sub_effects is a list", read_text(A "sub_effects=b, other.mod:c , overrosa:casing\n") == 1 &&
                                       strcmp(records[0].sub_effects, "b,other.mod:c,overrosa:casing") == 0);
    check("a model of the base game", read_text(A "model=overrosa:casing\n") == 1 && strcmp(records[0].model, EFFECT_MODEL_CASING) == 0);
}

static void test_refused(void)
{
    static const char *const bad[] = {
        A,                                  A "sound_volume=1\n",
        A "sound=../x\n",                   A "sound=x y\n",
        A "sound=x\ncount=33\n",            A "sound=x\ncount=1.5\n",
        A "sound=x\nlifetime=0\n",          A "sound=x\nlifetime=99999\n",
        A "sound=x\nsound_volume=nan\n",    A "sound=x\nsize=1e9\n",
        A "sound=x\nsound=y\n",             A "sound=x\nnothing=1\n",
        A "sound=x\nvelocity=1,2\n",        A "sound=x\nvelocity=0,0,5\n",
        A "sub_effects=a,b,c,d,e,f,g,h,i\n", A "sub_effects=a,,b\n",
        A "model=x\nsize=1\n",              A "texture=x\nland_effect=y\n",
        A "sound=x\nattach_point=a:b\n",    "[a b]\ntype=effect\nsound=x\n",
        A "sound\n",                        A "model=other.mod:\n",
        A "model=overrosa:car\n",             A "model=other.mod:cap.csm\n",
    };
    char name[40];
    size_t i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        snprintf(name, sizeof name, "bad section %d is refused", (int)i);
        check(name, read_text(bad[i]) == 0 && parse.issue_count > 0);
    }
    check("a file of another mod", read_text(A "model=other.mod:cap\nsound=other.mod:cap\n") == 1 && strcmp(records[0].model, "other.mod:cap") == 0);
    check("a name that comes twice is refused", read_text(A "sound=x\n[A]\ntype=effect\nsound=y\n") == 1 && parse.issue_count == 1);
    check("a bad section does not stop the next one",
          read_text(A "bad=1\n[b]\ntype=effect\nsound=y\n") == 1 && strcmp(records[0].name, "b") == 0);
#define ONE(n) "[" n "]\ntype=effect\nsound=x\n"
    check("no room is an issue", read_text(ONE("a") ONE("b") ONE("c") ONE("d") ONE("e")) == 4 && parse.issue_count == 1);
#undef ONE
}

static const char *const files[] = {
    "[gun]\ntype=item\nmass=1\nsize=1,1,1\nfire_effect=pop\n[pop]\ntype=effect\nsound=pop\n[pop]\ntype=effect\nsound=again\n",
    "[pop]\ntype=effect\nsound=b\n[bad]\ntype=effect\n",
};

static int read_file(void *context, const char *file, char *buffer, size_t size)
{
    const char *text = file[0] == '0' ? files[0] : file[0] == '1' ? files[1] : NULL;

    (void)context;
    if (text == NULL || strlen(text) > size)
        return -1;
    memcpy(buffer, text, strlen(text));
    return (int)strlen(text);
}

static void test_catalog(void)
{
    static EffectCatalog catalog;
    static ItemCatalog items;
    static ModSource sources[3] = {{"one", "0"}, {"two", "1"}, {"one", "missing"}};
    char why[MOD_ISSUE_TEXT_SIZE];

    check("the catalog has the effects of both mods", effect_catalog_build(&catalog, sources, 3, read_file, NULL) == 2);
    check("the numbers follow the order of the mods", effect_catalog_find(&catalog, "one", "POP") == 0 && effect_catalog_find(&catalog, "two", "pop") == 1);
    check("the first of two records stays", strcmp(catalog.entries[0].record.sound, "pop") == 0);
    check("an effect of no mod is not found", effect_catalog_find(&catalog, "two", "bad") == -1 && effect_catalog_find(&catalog, "no", "pop") == -1);
    check("the bad parts are issues", catalog.issue_count == 2);
    /* Only the reader of the items tells a file that it cannot read, so the log has one line for each file. */
    item_catalog_build(&items, sources, 3, read_file, NULL, 0);
    check("a file that cannot be read is one issue of the items", items.issue_count == 1);
    check("a name gives its effect", effect_catalog_resolve(&catalog, "two", "pop") == 1 && effect_catalog_resolve(&catalog, "two", "one:pop") == 0 &&
                                         effect_catalog_resolve(&catalog, "two", "none") == EFFECT_NONE &&
                                         effect_catalog_resolve(&catalog, "two", "overrosa:casing") == EFFECT_BASE_FIRST + BASE_CASING);
    check("a wrong name gives nothing", effect_catalog_resolve(&catalog, "two", "overrosa:car") == EFFECT_NOT_SET && effect_catalog_resolve(&catalog, "two", "") == EFFECT_NOT_SET &&
                                            effect_catalog_resolve(&catalog, "two", NULL) == EFFECT_NOT_SET);
    check("the check of a file reads the effects", mod_records_check(files[1], strlen(files[1]), why, sizeof why) != NULL &&
                                                       mod_records_check("[a]\ntype=effect\nsound=x\n", 24, why, sizeof why) == NULL);
}

int main(void)
{
    test_defaults();
    test_refused();
    test_catalog();
    printf("effects: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
