/* Test of the effect records and the effect catalog. It needs no game file and no window. */
#include <stdio.h>
#include <string.h>

#include "effect_catalog.h"
#include "records_help.h"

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
    check("a picture has no gravity and keeps its size", records[0].gravity == 0.0f && records[0].size.count == 1 && records[0].size.values[0].low == 0.5f &&
                                                              records[0].count == 1 && records[0].glow == 1 && records[0].follow == 1 &&
                                                              records[0].collision == EFFECT_HIT_NONE && records[0].shading == EFFECT_SHADE_NONE &&
                                                              records[0].sound_volume.low == 1.0f && records[0].sound_volume.high == 1.0f);
    check("a piece has gravity",
          read_text("[cap]\ntype=effect\nmodel=cap\ntexture=pink\nland_effect=tick\nvelocity=0.02, 0.03, 0\n") == 1 && records[0].gravity == 1.0f &&
              strcmp(records[0].land_effect, "tick") == 0 && records[0].velocity[1] == 0.03f);
    check("a piece bounces, turns and has the size of its model", records[0].collision == EFFECT_HIT_BOUNCE && records[0].tumble == 1 && records[0].size.count == 0 &&
                                                                       records[0].follow == 0 && records[0].glow == 0 && records[0].shading == EFFECT_SHADE_SMOOTH &&
                                                                       records[0].facing == EFFECT_FACE_NONE);
    check("a piece takes the keys of a picture", read_text(A "model=x\nlifetime=1s\nsize=0 > 2m > 0\ncolor=#FF0000 > 0, 0, 1\nalpha=1 > 0\nglow=true\nspin=0\n") == 1 &&
                                                     records[0].size.count == 3 && records[0].color.count == 2 && records[0].glow == 1 && records[0].tumble == 0);
    check("a picture that hits the world does not follow", read_text(A "texture=x\ncollision=stick\nland_effect=y\n") == 1 && records[0].follow == 0);
    check("a mark on a surface does not follow", read_text(A "texture=x\nfacing=surface\n") == 1 && records[0].follow == 0);
    check("stretch goes along the way", read_text(A "texture=x\nstretch=0.1\n") == 1 && records[0].facing == EFFECT_FACE_VELOCITY);
    check("a rate starts nothing at once", read_text(A "texture=x\nrate=20\nduration=2s\n") == 1 && records[0].count == 0 && records[0].duration == 120);
    check("a rate with a count", read_text(A "texture=x\nrate=20\nduration=2s\ncount=4\n") == 1 && records[0].count == 4);
    check("the shape has one or three sides", read_text(A "texture=x\nshape=box\nshape_size=2m\n") == 1 && records[0].shape_size[1] == 2.0f &&
                                                  read_text(A "texture=x\nshape=box\nshape_size=1, 2, 3\n") == 1 && records[0].shape_size[2] == 3.0f);
    check("the frames of a texture", read_text(A "texture=x\nframes=8, 4\nframe_blend=true\n") == 1 && records[0].frames[0] == 8 && records[0].frames[1] == 4);
    check("a place on the thing", read_text(A "texture=x\nattach_point=0, 1m, -0.5\n") == 1 && records[0].attach_point.has_place &&
                                      records[0].attach_point.place[1] == 1.0f && records[0].attach_point.name[0] == 0 &&
                                      read_text(A "texture=x\nattach_point=muzzle\n") == 1 && strcmp(records[0].attach_point.name, "muzzle") == 0 &&
                                      read_text(A "texture=x\nattach_point=0, 1\n") == 0);
    check("effects by chance", read_text(A "random_effects=b*3, other.mod:c, overrosa:dust*2\n") == 1 &&
                                   strcmp(records[0].random_effects, "b*3,other.mod:c,overrosa:dust*2") == 0);
    check("a shake alone is an effect", read_text(A "shake=1\n") == 1 && records[0].shake_range == 32.0f);
    check("the speed of an effect", read_text(A "texture=x\ntime_scale=0.5\n") == 1 && records[0].time_scale == 0.5f && read_text(A "texture=x\n") == 1 &&
                                        records[0].time_scale == 1.0f);
    check("a condition with the height", read_text(A "texture=x\ncondition=height<3m\n") == 1 && strcmp(records[0].condition, "height<3m") == 0);
    check("a piece in a vortex goes through the world", read_text(A "model=x\nshape=disc\nshape_size=2m\nvortex=6m/s\n") == 1 &&
                                                           records[0].collision == EFFECT_HIT_NONE && records[0].vortex > 0.09f);
    check("a light alone is an effect", read_text(A "light=0 > 2 > 0\nlight_color=#FF8000\nlight_range=20m\nlifetime=1s\n") == 1 && records[0].light.count == 3 &&
                                           records[0].light_range == 20.0f && records[0].light_color.count == 1);
    check("the range of a light", read_text(A "light=1\n") == 1 && records[0].light_range == EFFECT_LIGHT_RANGE);
    check("a part has no light and no shadow with no key", read_text(A "model=x\n") == 1 && records[0].light.count == 0 && records[0].cast_shadow == 0);
    check("a piece can have no gravity", read_text("[cap]\ntype=effect\nmodel=cap\ngravity=0\n") == 1 && records[0].gravity == 0.0f);
    check("sub_effects is a list", read_text(A "sub_effects=b, other.mod:c , overrosa:casing\n") == 1 &&
                                       strcmp(records[0].sub_effects, "b,other.mod:c,overrosa:casing") == 0);
    check("a rate with no duration runs for one second", read_text(A "texture=x\nrate=5\n") == 1 && records[0].duration == 60);
    check("models by chance", read_text(A "model=x, other.mod:y , overrosa:debris\n") == 1 && strcmp(records[0].model, "x,other.mod:y,overrosa:debris") == 0);
    check("a model of the base game", read_text(A "model=overrosa:casing\n") == 1 && strcmp(records[0].model, EFFECT_MODEL_CASING) == 0);
}

static void test_refused(void)
{
    static const char *const bad[] = {
        A,                                  A "sound_volume=1\n",
        A "sound=../x\n",                   A "sound=x y\n",
        A "sound=x\ncount=65\n",            A "sound=x\ncount=1.5\n",
        A "sound=x\nlifetime=0\n",          A "sound=x\nlifetime=999999\n",
        A "sound=x\nsound_volume=nan\n",    A "sound=x\nsize=1e9\n",
        A "sound=x\nsound=y\n",             A "sound=x\nnothing=1\n",
        A "sound=x\nvelocity=1,2\n",        A "sound=x\nvelocity=0,0,5\n",
        A "sub_effects=a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p,q\n", A "sub_effects=a,,b\n",
        A "model=x\nframes=2, 2\n",         A "texture=x\nland_effect=y\n",
        A "texture=x\nrate=-5\n",           A "texture=x\nduration=5\n",
        A "texture=x\nshape_size=2\n",      A "texture=x\nframe_rate=5\n",
        A "sound=x\noutline_color=#000000\n", A "sound=x\nshake_range=5\n",
        A "sound=x\nframes=2, 2\n",         A "texture=x\nframes=2\n",
        A "sound=x\nlight_range=5\n",       A "sound=x\nlight_color=#FFFFFF\n",
        A "light=5\n",                      A "light=1\nlight_range=4097\n",
        A "texture=x\nframes=2, 65\n",      A "texture=x\nframes=2, 2, 2\n",
        A "texture=x\nfollow=true\ncollision=stick\n", A "texture=x\nfollow=true\nfacing=surface\n",
        A "model=x\nsize=0 > 1\n",          A "random_effects=b*0\n",
        A "random_effects=b*3*3\n",         A "sub_effects=b*3\n",
        A "texture=x\ncollision=die\n",     A "texture=x\nend_size=2\n",
        A "sound=x\nattach_point=a:b\n",    "[a b]\ntype=effect\nsound=x\n",
        A "sound\n",                        A "model=other.mod:\n",
        A "model=overrosa:car\n",             A "model=other.mod:cap.csm\n",
        A "texture=x\ntime_scale=0\n",     A "texture=x\nvortex=1\n",
        A "texture=x\ncondition=health<3\n", A "texture=x\ncondition=self.height<3\n",
        A "model=x\nshape=disc\nshape_size=2\nvortex=1\ncollision=bounce\n", A "texture=x\ncondition=height<3kg\n",
        A "model=x, overrosa:car\n",          A "model=x,,y\n",
        A "model=a,b,c,d,e,f,g,h,i\n",        A "model=x, y.csm\n",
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
    static ModSource sources[3] = {{"one", "0"}, {"two", "1"}, {"one", "missing"}};
    const ModBuild *build = records_build(sources, 3, read_file, NULL);
    char why[MOD_ISSUE_TEXT_SIZE];

    check("the catalog has the effects of both mods", effect_catalog_build(&catalog, build->server.bytes, build->server.length) == 2);
    check("the numbers follow the order of the mods", effect_catalog_find(&catalog, "one", "POP") == 0 && effect_catalog_find(&catalog, "two", "pop") == 1);
    check("the first of two records stays", strcmp(catalog.entries[0].record.sound, "pop") == 0);
    check("an effect of no mod is not found", effect_catalog_find(&catalog, "two", "bad") == -1 && effect_catalog_find(&catalog, "no", "pop") == -1);
    check("the bad parts are issues of the build: the name twice, the empty effect, the missing file",
          catalog.issue_count == 0 && build->issues.count == 3);
    check("a name gives its effect", effect_catalog_resolve(&catalog, "two", "pop") == 1 && effect_catalog_resolve(&catalog, "two", "one:pop") == 0 &&
                                         effect_catalog_resolve(&catalog, "two", "none") == EFFECT_NONE &&
                                         effect_catalog_resolve(&catalog, "two", "overrosa:casing") == EFFECT_BASE_FIRST + BASE_CASING);
    check("a wrong name gives nothing", effect_catalog_resolve(&catalog, "two", "overrosa:car") == EFFECT_NOT_SET && effect_catalog_resolve(&catalog, "two", "") == EFFECT_NOT_SET &&
                                            effect_catalog_resolve(&catalog, "two", NULL) == EFFECT_NOT_SET);
    check("an effect of the game has its number in a packet", effect_catalog_to_wire(&catalog, EFFECT_BASE_FIRST + BASE_DUST) == BASE_DUST);
    check("the check of a file reads the effects", records_check(files[1], strlen(files[1]), why, sizeof why) != NULL &&
                                                       records_check("[a]\ntype=effect\nsound=x\n", 24, why, sizeof why) == NULL);
}

int main(void)
{
    test_defaults();
    test_refused();
    test_catalog();
    printf("effects: %d checks, %d failed\n", checks, failures);
    return failures != 0;
}
