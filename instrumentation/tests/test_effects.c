/* Test of the effect records and the effect catalog. It needs no game file and no window. */
#include <stdio.h>
#include <string.h>

#include "content_file.h"
#include "effect_catalog.h"

static int failures, checks;

static void check(const char *what, int ok)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

static EffectRecord records[4];
static EffectParse parse;
static ItemIssue issues[4];

static int read_text(const char *text)
{
    memset(&parse, 0, sizeof parse);
    parse.records = records;
    parse.max = 4;
    parse.issues = issues;
    parse.max_issues = 4;
    return effect_records_parse(&parse, text, strlen(text));
}

static void test_defaults(void)
{
    check("a picture is read", read_text("[puff]\ntexture=smoke\nsize=0.5\n") == 1);
    check("a picture has no gravity and keeps its size", records[0].gravity == 0.0f && records[0].end_size == 0.5f && records[0].count == 1 &&
                                                              records[0].glow == 1 && records[0].follow == 1 && records[0].volume == 1.0f);
    check("a piece has gravity", read_text("[cap]\nmodel=cap\ntexture=pink\non_land=tick\nvelocity=0.02, 0.03, 0\n") == 1 && records[0].gravity == 1.0f &&
                                     strcmp(records[0].on_land, "tick") == 0 && records[0].velocity[1] == 0.03f);
    check("a piece can have no gravity", read_text("[cap]\nmodel=cap\ngravity=0\n") == 1 && records[0].gravity == 0.0f);
    check("with is a list", read_text("[a]\nwith=b, other.mod:c , base:casing\n") == 1 && records[0].with_count == 3 &&
                                strcmp(records[0].with[1], "other.mod:c") == 0 && strcmp(records[0].with[2], "base:casing") == 0);
}

static void test_refused(void)
{
    static const char *const bad[] = {
        "[a]\n",                            "[a]\nvolume=1\n",
        "[a]\nsound=../x\n",                "[a]\nsound=x y\n",
        "[a]\nsound=x\ncount=33\n",         "[a]\nsound=x\ncount=1.5\n",
        "[a]\nsound=x\nlife=0\n",           "[a]\nsound=x\nlife=99999\n",
        "[a]\nsound=x\nvolume=nan\n",       "[a]\nsound=x\nsize=1e9\n",
        "[a]\nsound=x\nsound=y\n",          "[a]\nsound=x\nnothing=1\n",
        "[a]\nsound=x\nvelocity=1,2\n",     "[a]\nsound=x\nvelocity=0,0,5\n",
        "[a]\nwith=a,b,c,d,e,f,g,h,i\n",    "[a]\nwith=a,,b\n",
        "[a]\nmodel=x\nsize=1\n",           "[a]\ntexture=x\non_land=y\n",
        "[a]\nsound=x\nat=a:b\n",           "[a b]\nsound=x\n",
        "[a]\nsound\n",                    "[a]\nmodel=other.mod:cap\n",
        "[a]\nmodel=base:car\n",
    };
    char name[40];
    size_t i;

    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        snprintf(name, sizeof name, "bad section %d is refused", (int)i);
        check(name, read_text(bad[i]) == 0 && parse.issue_count > 0);
    }
    check("a name that comes twice is refused", read_text("[a]\nsound=x\n[A]\nsound=y\n") == 1 && parse.issue_count == 1);
    check("a bad section does not stop the next one", read_text("[a]\nbad=1\n[b]\nsound=y\n") == 1 && strcmp(records[0].name, "b") == 0);
    check("no room is an issue", read_text("[a]\nsound=x\n[b]\nsound=x\n[c]\nsound=x\n[d]\nsound=x\n[e]\nsound=x\n") == 4 && parse.issue_count == 1);
}

static const char *const files[] = {
    "[gun]\ntype=item\nmass=1\nsize=1,1,1\non_fire=pop\n[pop]\ntype=effect\nsound=pop\n[pop]\ntype=effect\nsound=again\n",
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
    static ItemSource sources[4] = {{"one", "0", 1}, {"two", "1", 1}, {"one", "0", 0}, {"one", "missing", 1}};
    char why[160];

    check("the catalog has the effects of both mods", effect_catalog_build(&catalog, sources, 4, read_file, NULL) == 2);
    check("the numbers follow the order of the mods", effect_catalog_find(&catalog, "one", "POP") == 0 && effect_catalog_find(&catalog, "two", "pop") == 1);
    check("the first of two records stays", strcmp(catalog.entries[0].record.sound, "pop") == 0);
    check("an effect of no mod is not found", effect_catalog_find(&catalog, "two", "bad") == -1 && effect_catalog_find(&catalog, "no", "pop") == -1);
    check("the bad parts are issues", catalog.issue_count == 3);
    check("a name gives its effect", effect_catalog_resolve(&catalog, "two", "pop") == 1 && effect_catalog_resolve(&catalog, "two", "one:pop") == 0 &&
                                         effect_catalog_resolve(&catalog, "two", "none") == EFFECT_NONE &&
                                         effect_catalog_resolve(&catalog, "two", "base:casing") == EFFECT_BASE_FIRST + BASE_CASING);
    check("a wrong name gives nothing", effect_catalog_resolve(&catalog, "two", "base:car") == EFFECT_NOT_SET && effect_catalog_resolve(&catalog, "two", "") == EFFECT_NOT_SET &&
                                            effect_catalog_resolve(&catalog, "two", NULL) == EFFECT_NOT_SET);
    check("content_check reads the effects", content_check(files[1], strlen(files[1]), why, sizeof why) != NULL &&
                                                 content_check("[a]\ntype=effect\nsound=x\n", 24, why, sizeof why) == NULL);
}

int main(void)
{
    test_defaults();
    test_refused();
    test_catalog();
    printf("effects: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
