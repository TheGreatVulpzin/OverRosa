/* The work that the server does on the files of the mods before the game reads them: the needs and the options of mod.ini (mod_package.c), and
 * the parents, the patches, the groups and the conditions of the records (mod_resolve.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_resolve.h"

static int failures, checks;

static void check(const char *name, int ok)
{
    checks++;
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

/* ---- mods in memory ---- */

#define MODS 6

static ModPackage packages[MODS];
static const ModPackage *list[MODS];
static ModSource sources[MODS];
static const char *files[MODS];
static int count;
static ModResolved *resolved;

static int read_text(void *context, const char *file, char *buffer, size_t size)
{
    const char *text = files[atoi(file)];
    const size_t length = text != NULL ? strlen(text) : size + 1;

    (void)context;
    if (length > size)
        return -1;
    memcpy(buffer, text, length);
    return (int)length;
}

static void clear(void)
{
    count = 0;
}

/* Add a mod: its mod.ini and its one file of records. */
static void add(const char *ini, const char *records)
{
    ModPackage *p = &packages[count];

    if (!mod_package_read(ini, strlen(ini), p))
        printf("  %s\n", p->wrong);
    check("the mod.ini of a test is good", p->wrong[0] == 0);
    list[count] = p;
    snprintf(sources[count].mod, sizeof sources[count].mod, "%s", p->id);
    snprintf(sources[count].file, sizeof sources[count].file, "%d", count);
    files[count] = records;
    count++;
}

static void run_with(const char *game)
{
    ModResolveInput in = {0};

    mod_resolved_free(resolved);
    in.packages = list;
    in.package_count = count;
    in.sources = sources;
    in.source_count = count;
    in.read = read_text;
    in.game = game;
    in.game_length = game != NULL ? strlen(game) : 0;
    resolved = mod_resolve(&in);
    check("the memory is enough", resolved != NULL);
}

static void run(void)
{
    run_with(NULL);
}

static void run_one(const char *records)
{
    clear();
    add("id=demo\nversion=1.0\n", records);
    run();
}

/* The value of a key in a record, or NULL when the record or the key is not there. */
static const char *value(const char *mod, const char *name, const char *key)
{
    static char out[1100];
    const ModResolvedRecord *r = mod_resolved_find(resolved, NULL, mod, name);
    char wanted[80];
    const char *at;
    size_t n;

    snprintf(wanted, sizeof wanted, "\n%s=", key);
    at = r != NULL ? strstr(r->text, wanted) : NULL;
    if (at == NULL)
        return NULL;
    at += strlen(wanted);
    n = strcspn(at, "\n");
    memcpy(out, at, n);
    out[n] = 0;
    return out;
}

static int is(const char *mod, const char *name, const char *key, const char *wanted)
{
    const char *have = value(mod, name, key);
    const int same = have == NULL || wanted == NULL ? have == wanted : strcmp(have, wanted) == 0;

    if (!same)
        printf("  %s:%s %s is \"%s\", expected \"%s\"\n", mod, name, key, have != NULL ? have : "(none)", wanted != NULL ? wanted : "(none)");
    return same;
}

static int has(const ModTexts *texts, const char *part)
{
    int i;

    for (i = 0; i < texts->count; i++)
        if (strstr(texts->items[i], part) != NULL)
            return 1;
    printf("  no text with \"%s\" in:\n", part);
    for (i = 0; i < texts->count; i++)
        printf("    %s\n", texts->items[i]);
    return 0;
}

static int clean(void)
{
    int i;

    for (i = 0; i < resolved->issues.count; i++)
        printf("  issue: %s\n", resolved->issues.items[i]);
    for (i = 0; i < resolved->warnings.count; i++)
        printf("  warning: %s\n", resolved->warnings.items[i]);
    return resolved->issues.count == 0 && resolved->warnings.count == 0;
}

static int exists(const char *mod, const char *name)
{
    return mod_resolved_find(resolved, NULL, mod, name) != NULL;
}

#define THING "type=item\nmass=1\nsize=1, 1, 1\n"

/* ---- the records ---- */

static void test_plain(void)
{
    run_one("; a file\n[box]\n" THING "price=5\nx.color=red\n[bang]\ntype=effect\nsound=bang\n");
    check("a plain file has no message", clean());
    check("each record comes through", resolved->count == 2 && exists("demo", "box") && exists("DEMO", "BANG"));
    check("a value stays as it is", is("demo", "box", "size", "1, 1, 1") && is("demo", "box", "price", "5"));
    check("a key of a script does not go to the game", is("demo", "box", "x.color", NULL));
    check("the text is a section", strcmp(mod_resolved_find(resolved, NULL, "demo", "bang")->text, "[bang]\ntype=effect\nsound=bang\n") == 0);

    run_one("[a]\n" THING "masss=2\n[b]\n" THING "price=many\n[c]\n" THING);
    check("a bad section does not take the others", resolved->count == 1 && exists("demo", "c"));
    check("the message has the file, the line and a hint", has(&resolved->issues, "demo: 0:5: [a] unknown key \"masss\", did you mean \"mass\"?"));
    check("the message of a value", has(&resolved->issues, "demo: 0:10: [b] price: invalid value \"many\", expected"));
    run_one("[a]\nmass=1\n[b]\ntype=itm\n[c]\ntype=item\ntype=item\n[d]\n" THING "mass=2\n");
    check("the key type", has(&resolved->issues, "[a] missing key \"type\"") && has(&resolved->issues, "[b] type: invalid value \"itm\"") &&
                              has(&resolved->issues, "[c] duplicate key \"type\"") && has(&resolved->issues, "[d] duplicate key \"mass\""));
    run_one("mass=1\n[a b]\ntype=item\n[c]\nword\n[d]\n" THING "[d]\n" THING);
    check("lines with no form", has(&resolved->issues, "key outside of a section") && has(&resolved->issues, "invalid section name \"a b\"") &&
                                    has(&resolved->issues, "invalid line \"word\"") && has(&resolved->issues, "duplicate section name"));
    check("the first of two sections stays", resolved->count == 1);
}

static void test_parent(void)
{
    run_one("[child]\ntype=item\nparent=base\nmass=3\n[base]\n" THING "title=Base\nprice=100\nshop=overrosa:guns\ntexture=wood\nammo=7\n");
    check("a parent can come later in the file", clean() && resolved->count == 2);
    check("the child takes the keys", is("demo", "child", "size", "1, 1, 1") && is("demo", "child", "ammo", "7") && is("demo", "child", "texture", "wood"));
    check("the value of the child wins", is("demo", "child", "mass", "3") && is("demo", "base", "mass", "1"));
    check("the sale and the title stay with the parent", is("demo", "child", "price", NULL) && is("demo", "child", "shop", NULL) &&
                                                             is("demo", "child", "title", NULL) && is("demo", "child", "parent", NULL));

    run_one("[shape]\ntype=item\ntemplate=true\nsize=1, 2, 3\n[a]\ntype=item\nparent=shape\nmass=1\n");
    check("a template is no thing, and it may miss a key", clean() && resolved->count == 1 && is("demo", "a", "size", "1, 2, 3"));
    run_one("[shape]\ntype=item\ntemplate=true\nsize=1, 2, 3\ntexture=wood\nammo=4\n[a]\ntype=item\nparent=shape\nmass=1\nsize*=2\nammo+=3\ntexture=none\n");
    check("a child changes a number of its parent", clean() && is("demo", "a", "size", "2, 4, 6") && is("demo", "a", "ammo", "7"));
    check("none takes a value away", is("demo", "a", "texture", NULL));

    run_one("[a]\n" THING "[b]\ntype=item\nparent=a\n[c]\ntype=item\nparent=b\n[d]\ntype=item\nparent=c\n[e]\ntype=item\nparent=d\n"
            "[f]\ntype=item\nparent=e\n[g]\ntype=item\nparent=f\n");
    check("4 levels", resolved->count == 5 && exists("demo", "e") && !exists("demo", "f"));
    check("too many levels", has(&resolved->issues, "[f] parent: too many levels (max 4)"));
    run_one("[a]\ntype=item\nparent=b\n[b]\ntype=item\nparent=a\n[c]\ntype=item\nparent=c\n[d]\n" THING);
    check("a circle ends", resolved->count == 1 && has(&resolved->issues, "[a] parent: circular reference") && has(&resolved->issues, "[c] parent: circular"));
    run_one("[rifle]\n" THING "[b]\ntype=item\nparent=rifl\nmass=2\n[c]\ntype=item\nparent=overrosa:ak47\n[d]\ntype=item\nparent=none\n[e]\ntype=item\nparent=bad\n"
            "[bad]\n" THING "mass=2\n");
    check("a parent that is not there", has(&resolved->issues, "[b] parent: item \"rifl\" not found, did you mean \"rifle\"?"));
    check("a thing of the game with no record", has(&resolved->issues, "[c] parent: item \"overrosa:ak47\" cannot be a parent"));
    check("parent=none", has(&resolved->issues, "[d] parent: invalid value \"none\""));
    check("a bad parent takes the child with one message", resolved->issues.count == 4 && resolved->count == 1);

    run_one("[car]\ntype=vehicle\ntemplate=true\nparent=overrosa:beamer\nmass=900\n[fast]\ntype=vehicle\nparent=car\ndrive.power=2\n");
    check("a vehicle keeps the vehicle of the game", clean() && is("demo", "fast", "parent", "overrosa:beamer") && is("demo", "fast", "mass", "900"));
}

/* The operator of attachment.gun.<key> is for the gun that holds the piece, so the resolver keeps it. */
static void test_attachment(void)
{
    run_one("[heavy]\ntype=item\ntemplate=true\nsize=1, 1, 1\nattachment.gun.recoil*=0.5\nattachment.gun.zoom=4\n[piece]\ntype=item\nparent=heavy\nmass=1\n"
            "attachment.gun.recoil+=2\nattachment.gun.zoom=8\n");
    check("a piece keeps its operators", clean() && is("demo", "piece", "attachment.gun.recoil*", "0.5") && is("demo", "piece", "attachment.gun.recoil+", "2") &&
                                             is("demo", "piece", "attachment.gun.zoom", "8"));
    run_one("[piece]\n" THING "attachment.gun.recol*=0.5\n[text]\n" THING "attachment.gun.fire_mode*=2\n[fixed]\n" THING "attachment.gun.ammo_source=none\n");
    check("a key that the gun does not have", resolved->issues.count == 3 && has(&resolved->issues, "unknown key \"attachment.gun.recol*\", did you mean"));
    check("an operator on a word", has(&resolved->issues, "attachment.gun.fire_mode: *= requires a number"));
    check("a key that a piece cannot change", has(&resolved->issues, "attachment.gun.ammo_source: this key cannot be changed here"));
    run_one("[heavy]\ntype=item\ntemplate=true\nsize=1, 1, 1\nattachment.gun.zoom=4\n[piece]\ntype=item\nparent=heavy\nmass=1\nattachment.gun.zoom=none\n");
    check("none takes a change away", clean() && is("demo", "piece", "attachment.gun.zoom", NULL));
}

static void test_other_mod(void)
{
    clear();
    add("id=demo.lib\nversion=1.0\n", "[gun]\n" THING "model=gun\nfire_effect=bang\ngun.bullet=nail\nfits_in=box\n[bang]\ntype=effect\nsound=bang\n[box]\n" THING
                                      "[nail]\ntype=bullet\nmass=0.01\ndrag=0\ncaliber=0.01\nlength=0.01\n");
    add("id=demo.use\nversion=1.0\n", "[mine]\ntype=item\nparent=demo.lib:gun\nmass=2\nload_effect=click\n[click]\ntype=effect\nsound=click\n");
    run();
    check("a parent of another mod", clean() && is("demo.use", "mine", "mass", "2"));
    check("the names of the parent keep their mod", is("demo.use", "mine", "fire_effect", "demo.lib:bang") && is("demo.use", "mine", "gun.bullet", "demo.lib:nail") &&
                                                        is("demo.use", "mine", "model", "demo.lib:gun") && is("demo.use", "mine", "fits_in", "demo.lib:box"));
    check("the names of the child stay short", is("demo.use", "mine", "load_effect", "click"));
    check("the parent does not change", is("demo.lib", "gun", "fire_effect", "bang"));
}

static void test_patch(void)
{
    clear();
    add("id=a\nversion=1.0\n", "[gun]\n" THING "price=100\nammo=10\ntexture=wood\ngun.bullet=overrosa:ak47_bullet\ngun.fire_delay=100ms\n[old]\n" THING);
    add("id=b\nversion=1.0\n", "[cheap]\ntype=patch\npatch=a:gun\nprice+=10\ngun.fire_delay*=2\ntexture=steel\n[no_old]\ntype=patch\npatch=a:old\nremove=true\n");
    add("id=c\nversion=1.0\n", "[half]\ntype=patch\npatch=a:gun\nprice*=0.5\nammo-=4\ntexture=gold\n");
    run();
    check("every *= comes before every +=", is("a", "gun", "price", "60"));
    check("a time keeps its value in ticks", is("a", "gun", "gun.fire_delay", "12"));
    check("take away from a number", is("a", "gun", "ammo", "6"));
    check("the later mod wins, and its file is its own", is("a", "gun", "texture", "c:gold"));
    check("a warning names the two mods", resolved->warnings.count == 1 && has(&resolved->warnings, "c: 2:6: [half] texture: mod \"b\" also sets it for a:gun, this value wins"));
    check("a patch removes a thing", !exists("a", "old") && resolved->count == 1 && resolved->issues.count == 0);
    check("the report says who changed what", has(&resolved->changes, "c: [half] a:gun: price: 100 to 50") && has(&resolved->changes, "b: [cheap] a:gun: price: 50 to 60"));

    clear();
    add("id=a\nversion=1.0\n", "[gun]\n" THING "price=100\n[child]\ntype=item\nparent=gun\n[heavy]\ntype=patch\npatch=gun\nmass*=5\n");
    run();
    check("a child takes the patch of its parent", clean() && is("a", "child", "mass", "5"));

    run_one("[gun]\n" THING "ammo=900\n[p1]\ntype=patch\npatch=gun\nammo*=5\n[p2]\ntype=patch\npatch=gun\nprice*=2\n[p3]\ntype=patch\npatch=gum\n"
            "[p4]\ntype=patch\npatch=gum\nif_missing=skip\n[p5]\ntype=patch\npatch=gun\nmas=2\n[p6]\ntype=patch\npatch=gun\nmodel+=x\n[p7]\ntype=patch\n"
            "[p8]\ntype=patch\npatch=overrosa:ak47\nprice=1\n[p9]\ntype=patch\npatch=other:gun\n");
    check("a result past the limit stays at the limit", is("demo", "gun", "ammo", "1000") && has(&resolved->warnings, "[p1] ammo: the result for demo:gun is limited to 1000"));
    check("no value to change", has(&resolved->warnings, "[p2] price: *= requires a value in demo:gun"));
    check("a target that is not there", has(&resolved->issues, "[p3] patch: thing \"gum\" not found, did you mean \"gun\"?") && resolved->issues.count == 6);
    check("a key that the type does not have", has(&resolved->issues, "[p5] unknown key \"mas\", did you mean \"mass\"?"));
    check("+= on a text", has(&resolved->issues, "[p6] model: += requires a number or a list"));
    check("a patch with no target", has(&resolved->issues, "[p7] missing key \"patch\""));
    check("a thing of the game with no record", has(&resolved->issues, "[p8] patch: item \"overrosa:ak47\" cannot be changed"));
    check("a thing of a mod that is not there", has(&resolved->issues, "[p9] patch: thing \"other:gun\" not found"));

    run_one("[gun]\n" THING "[gun]\ntype=effect\nsound=x\n[p]\ntype=patch\npatch=gun\n");
    check("a name of two types", resolved->count == 2 && has(&resolved->issues, "[p] patch: \"gun\" is the name of more than one type"));
    run_one("[puff]\ntype=effect\ntexture=puff\nframes=4, 4\n[p]\ntype=patch\npatch=puff\nmodel=rock\n");
    check("the rules between keys hold after a patch", resolved->count == 0 && has(&resolved->issues, "[puff] frames: cannot be used with model"));
}

static void test_game(void)
{
    static const char game[] = "[ak47]\ntype=item\nmass=4\nsize=1, 1, 1\nprice=500\nammo=0\n[m16]\ntype=item\nmass=3\nsize=1, 1, 1\n";

    clear();
    add("id=a\nversion=1.0\n", "[mine]\ntype=item\nparent=overrosa:ak47\n");
    run_with(game);
    check("a thing of the game as a parent", clean() && resolved->count == 1 && is("a", "mine", "mass", "4") && is("a", "mine", "price", NULL));
    clear();
    add("id=a\nversion=1.0\n", "[cheap]\ntype=patch\npatch=overrosa:ak47\nprice*=0.5\nfire_effect=bang\n[bang]\ntype=effect\nsound=bang\n");
    run_with(game);
    check("a patch of the game", clean() && is("overrosa", "ak47", "price", "250") && is("overrosa", "ak47", "fire_effect", "a:bang"));
    check("only a thing that changed is there, and it is first", resolved->count == 2 && strcmp(resolved->records[0].name, "ak47") == 0 && resolved->records[0].source == -1);
    clear();
    add("id=a\nversion=1.0\n", "[no]\ntype=patch\npatch=overrosa:ak47\nremove=true\n[wrong]\ntype=patch\npatch=overrosa:m16\ntemplate=true\n");
    run_with(game);
    check("a thing of the game cannot go away", resolved->count == 0 && has(&resolved->issues, "[no] remove: a thing of the game cannot be removed"));
    clear();
    add("id=a\nversion=1.0\n", "[guns]\ntype=tag\nmembers=overrosa:ak47, mine\n[mine]\ntype=item\nparent=overrosa:ak47\n[heavy]\ntype=patch\npatch=#guns\nmass*=2\n");
    run_with(game);
    check("a group with a thing of the game and its child", clean() && resolved->count == 2 && is("overrosa", "ak47", "mass", "8") && is("a", "mine", "mass", "8"));
    clear();
    add("id=a\nversion=1.0\n", "[slow]\ntype=patch\npatch=overrosa:town\nmass*=2\nparent=overrosa:limo\n[mine]\ntype=vehicle\nparent=overrosa:town\n"
                               "[other]\ntype=vehicle\nparent=overrosa:van\n[body]\ntype=vehicle\nparent=overrosa:plane\n");
    run_with("[town]\ntype=vehicle\nparent=overrosa:town\nmass=1000\n");
    check("a vehicle of the game with a patch", is("overrosa", "town", "mass", "2000") && is("overrosa", "town", "parent", "overrosa:limo"));
    check("a child takes the patch of a vehicle of the game", is("a", "mine", "mass", "2000") && is("a", "mine", "parent", "overrosa:limo"));
    check("a vehicle with no record stays a value", is("a", "other", "parent", "overrosa:van") && has(&resolved->issues, "[body] parent: invalid value"));
}

static void test_groups(void)
{
    clear();
    add("id=a\nversion=1.0\n", "[ak]\n" THING "tags=rifle, big\n[sk]\ntype=item\nparent=ak\ntags-=big\n[pistol]\n" THING "[shape]\n" THING "template=true\ntags=rifle\n"
                               "[mag]\n" THING "fits_in=#rifle, pistol\n");
    add("id=b\nversion=1.0\n", "[mag2]\n" THING "fits_in=#a:rifle\n[late]\n" THING "tags=a:rifle\n[big]\ntype=patch\npatch=#a:big\nammo=9\n"
                               "[own]\ntype=tag\nmembers=a:pistol, late, overrosa:uzi\n[mag3]\n" THING "fits_in=#own\n");
    run();
    check("no message", clean());
    check("a group in a list", is("a", "mag", "fits_in", "ak,sk,b:late,pistol"));
    check("a group of another mod", is("b", "mag2", "fits_in", "a:ak,a:sk,late"));
    check("a group of the things of others", is("b", "mag3", "fits_in", "a:pistol,late,overrosa:uzi"));
    check("a patch of a group", is("a", "ak", "ammo", "9") && is("a", "pistol", "ammo", NULL));
    check("the tags are on the record", strcmp(mod_resolved_find(resolved, NULL, "a", "ak")->tags, "a:rifle,a:big") == 0);

    run_one("[a]\n" THING "tags=gun\nammo=2\nprice=10\n[b]\ntype=item\nparent=a\nprice=20\n[c]\ntype=item\nparent=b\nammo=5\n[d]\ntype=item\nparent=c\nammo+=1\n"
            "[p]\ntype=patch\npatch=#gun\nammo*=2\nprice*=2\n");
    check("a patch of a group counts one time for a child", clean() && is("demo", "a", "ammo", "4") && is("demo", "b", "ammo", "4") && is("demo", "d", "ammo", "11"));
    check("a value of the child gets the patch", is("demo", "c", "ammo", "10") && is("demo", "b", "price", "40") && is("demo", "a", "price", "20"));

    run_one("[a]\n" THING "tags=one\nfits_in=#two\n[p]\ntype=patch\npatch=#two\nmass=2\n[q]\ntype=patch\npatch=#one\ntags+=x\n[t]\ntype=tag\nmembers=b\n[u]\ntype=tag\n"
            "[r]\ntype=patch\npatch=a\ntags+=three\n[v]\n" THING "fits_in=#three\n");
    check("a group with no thing", is("demo", "a", "fits_in", "none") && has(&resolved->warnings, "[a] fits_in: tag \"#two\" has no item"));
    check("a patch of a group with no thing", has(&resolved->issues, "[p] tag \"#two\" not found or has no members"));
    check("a patch of a group cannot change the groups", has(&resolved->issues, "[q] tags: requires a patch of one thing"));
    check("a member that is not there", has(&resolved->issues, "[t] members: thing \"b\" not found") && has(&resolved->issues, "[u] missing key \"members\""));
    check("a patch adds a tag", is("demo", "v", "fits_in", "a"));

    clear();
    add("id=demo\nversion=1.0\n", "[k]\n" THING "key.unlocks=owned, #gate\n[box]\n" THING "container.slots=1\ntags=gate\n[p]\ntype=patch\npatch=overrosa:town\ntags=gate\n"
            "[mine]\ntype=item\nparent=overrosa:key\nkey.unlocks+=box\n[bad]\n" THING "key.unlocks=a b\n");
    run_with("[key]\n" THING "key.unlocks=owned\n[town]\ntype=vehicle\nparent=overrosa:town\nmass=1000\n");
    check("a group in a list of items and vehicles", is("demo", "k", "key.unlocks", "owned,overrosa:town,box"));
    check("a word of a list is no name of a mod", is("demo", "mine", "key.unlocks", "owned,box"));
    check("the message names the word", has(&resolved->issues, "[bad] key.unlocks: invalid value \"a b\", expected 1 to 16 entity names or owned with commas between them, or none"));

    run_one("[a]\n" THING "phone.number=12\n[b]\n" THING "money.max_stack_size=2\n[c]\n" THING "money.value=2\nammo=3\n[d]\n" THING "phone.number=1000\n");
    check("a number of three digits", has(&resolved->issues, "[a] phone.number: invalid value \"12\", expected 0 or a number from 1000 to 9999"));
    check("a stack with no value", has(&resolved->issues, "[b] money.max_stack_size: requires money.value"));
    check("a count that is used twice", has(&resolved->issues, "[c] ammo: cannot be used with money.value") && is("demo", "d", "phone.number", "1000"));
}

static void test_conditions(void)
{
    static const char ini[] = "id=demo\nversion=1.0\n[option.price]\ntitle=Price\nkind=int\ndefault=700\nmin=0\nmax=1000\n[option.sell]\ntitle=Sell\nkind=bool\ndefault=true\n"
                              "[option.mode]\ntitle=Mode\nkind=choice\nchoices=easy,hard\ndefault=hard\n[option.loud]\ntitle=Loud\nkind=bool\ndefault=false\nside=player\n";

    clear();
    add(ini, "[a]\n" THING "price=$price\n[b]\n" THING "if=option.sell\n[c]\n" THING "if=!option.sell\n[d]\n" THING "if=option.price>=700, option.mode=hard\n"
             "[e]\n" THING "if=option.price<700|option.mode=easy\n[f]\n" THING "if=mod.other\nprice=wrong\n[g]\n" THING "if=!mod.other, option.sell\n[h]\n" THING "title=$5 box\n[i]\n" THING "if=mod.other|mod.demo\n");
    run();
    check("the value of an option", clean() && is("demo", "a", "price", "700"));
    check("if with an option", exists("demo", "b") && !exists("demo", "c") && exists("demo", "d") && !exists("demo", "e"));
    check("if with a mod, with no message about a section that does not count", !exists("demo", "f") && exists("demo", "g") && exists("demo", "i"));
    check("a dollar sign in a text", is("demo", "h", "title", "$5 box"));
    {
        char why[MESSAGE_SIZE];
        ModOption *price = (ModOption *)mod_option_find(&packages[0], "price");

        check("the owner sets a value", mod_option_set(price, "default", "50", why, sizeof why));
        run();
        check("the value of the owner counts", is("demo", "a", "price", "50") && !exists("demo", "d") && exists("demo", "e"));
        check("a value past the limit", !mod_option_set(price, "default", "5000", why, sizeof why) && strstr(why, "from 0 to 1000") != NULL && strcmp(price->value, "50") == 0);
    }
    clear();
    add(ini, "[a]\n" THING "price=$pric\n[b]\n" THING "ammo=$loud\n[c]\n" THING "if=option.sel\n[d]\n" THING "if=option.price\n[e]\n" THING "if=option.mode>3\n[f]\n"
              THING "if=sell\n[g]\n" THING "if=!option.price=3\n[h]\n" THING "if=\n");
    run();
    check("an option that is not there", has(&resolved->issues, "[a] price: option \"pric\" not found, did you mean \"price\"?") && has(&resolved->issues, "[c] if: option \"sel\" not found"));
    check("an option of the player does not change the game", has(&resolved->issues, "[b] ammo: option \"loud\" has side=player"));
    check("a comparison with no sense", has(&resolved->issues, "[d] if: invalid value") && has(&resolved->issues, "[e] if: invalid value"));
    check("a condition with no kind", has(&resolved->issues, "[f] if: invalid value \"sell\", expected option.<name>") && has(&resolved->issues, "[g] if: invalid value"));
}

/* The name of a status in a condition is one of the mod that wrote the condition. */
static void test_condition_names(void)
{
    clear();
    add("id=a\nversion=1.0\n", "[cure]\ntype=action\naction=heal\namount=1\n[mine]\ntype=action\naction=heal\namount=1\ncondition=status.burn\n");
    add("id=b\nversion=1.0\n", "[p]\ntype=patch\npatch=a:cure\ncondition=bleeding|! target.Status.burn, status.a:wet, health<50\n");
    run();
    check("a condition from another mod names its own status", clean() && is("a", "cure", "condition", "bleeding|! target.Status.b:burn, status.a:wet, health<50"));
    check("a condition of the same mod keeps its text", is("a", "mine", "condition", "status.burn"));
}

/* ---- mod.ini ---- */

static char told[MODS][MESSAGE_SIZE];

static void tell(void *user, int package, const char *text)
{
    (void)user;
    snprintf(told[package], sizeof told[package], "%s", text);
}

/* Read each mod.ini and return the order as text: "0 2 1". */
static const char *order_of(const char *const *inis, int number)
{
    static char out[64];
    int order[MODS], i, n;

    memset(told, 0, sizeof told);
    for (i = 0; i < number; i++) {
        check("the mod.ini of an order is good", mod_package_read(inis[i], strlen(inis[i]), &packages[i]));
        list[i] = &packages[i];
    }
    n = mod_package_order(list, number, order, tell, NULL);
    out[0] = 0;
    for (i = 0; i < n; i++)
        snprintf(out + strlen(out), sizeof out - strlen(out), "%s%d", i > 0 ? " " : "", order[i]);
    return out;
}

static void test_order(void)
{
    static const char *const plain[] = {"id=a\nversion=1\n", "id=b\nversion=1\n", "id=c\nversion=1\n"};
    static const char *const needs[] = {"id=a\nversion=1\nrequires=c 1.2\n", "id=b\nversion=1\noptional=c, z\n", "id=c\nversion=1.10.0-beta\nafter=d\n", "id=d\nversion=1\n"};
    static const char *const missing[] = {"id=a\nversion=1\nrequires=b\n", "id=b\nversion=1\nrequires=c 2\n", "id=c\nversion=1.9\n", "id=d\nversion=1\noptional=c 2.0\n"};
    static const char *const circle[] = {"id=a\nversion=1\nrequires=b\n", "id=b\nversion=1\nrequires=a\n", "id=c\nversion=1\nafter=d\n", "id=d\nversion=1\nafter=c\n"};
    static const char *const fight[] = {"id=a\nversion=1\nconflicts=c\n", "id=b\nversion=1\nrequires=c\n", "id=c\nversion=1\n"};

    static const char *const libraries[] = {"id=a\nversion=1\nlibrary=true\n", "id=b\nversion=1\nlibrary=true\nrequires=c\n", "id=c\nversion=1\nlibrary=true\n",
                                            "id=d\nversion=1\nrequires=b\n", "id=e\nversion=1\noptional=f\n", "id=f\nversion=1\nlibrary=true\n"};
    static const char *const alone[] = {"id=a\nversion=1\nlibrary=true\n", "id=b\nversion=1\nlibrary=true\nrequires=a\n", "id=c\nversion=1\nrequires=b 2\n"};

    check("no need, no change", strcmp(order_of(plain, 3), "0 1 2") == 0);
    check("a mod comes after what it names", strcmp(order_of(needs, 4), "3 2 0 1") == 0);
    check("a missing need takes the next mod with it", strcmp(order_of(missing, 4), "2") == 0);
    check("the reasons", strcmp(told[1], "requires: mod \"c\" has version 1.9, expected 2 or later") == 0 && strcmp(told[0], "requires: mod \"b\" not found") == 0 &&
                             strstr(told[3], "optional: mod \"c\" has version") != NULL);
    check("a circle of requires stays out, one of after does not", strcmp(order_of(circle, 4), "2 3") == 0 && strstr(told[0], "circular") != NULL);
    check("a library loads when a mod needs it, also through another library", strcmp(order_of(libraries, 6), "2 1 3 5 4") == 0 && told[0][0] == 0);
    check("a library that no mod of the order needs stays out", strcmp(order_of(alone, 3), "") == 0 && told[0][0] == 0 && told[2][0] != 0);
    check("the later mod of a conflict stays out", strcmp(order_of(fight, 3), "0") == 0 && strstr(told[2], "conflicts: cannot be used with mod \"a\"") != NULL);
}

static const char *wrong_of(const char *ini)
{
    static ModPackage p;

    mod_package_read(ini, strlen(ini), &p);
    return p.wrong;
}

static void test_package(void)
{
    static ModPackage p;
    static const char workshop[] = "id=demo.guns\nname=Demo\nversion=1.2.0\nmin_api=1\nformat=2\nrequires=base.pack 1.2.0, lib.sounds\ntags=guns,fun\n";
    static const char odd[] = "id=Demo Guns\nversion=1\n", typo[] = "id=a\nversion=1\nconflict=b\n";

    check("a manifest in the form of the Workshop", mod_package_read(workshop, strlen(workshop), &p) && p.note[0] == 0 && p.requires.count == 2 &&
                                                        strcmp(p.requires.items[0].id, "base.pack") == 0 && strcmp(p.requires.items[0].version, "1.2.0") == 0 &&
                                                        strcmp(p.requires.items[1].id, "lib.sounds") == 0 && p.requires.items[1].version[0] == 0);
    check("an id that the Workshop refuses gives a note", mod_package_read(odd, strlen(odd), &p) && strstr(p.note, "for the Workshop") != NULL);
    check("unsafe_limits is true or false", mod_package_read("id=a\nversion=1\nunsafe_limits=true\n", 33, &p) && p.unsafe_limits == 1 && p.note[0] == 0 &&
                                            mod_package_read("id=a\nversion=1\n", 15, &p) && p.unsafe_limits == 0 &&
                                            strstr(wrong_of("id=a\nunsafe_limits=2\n"), "unsafe_limits: invalid value \"2\", expected true or false") != NULL);
    check("library is true or false", mod_package_read("id=a\nversion=1\nlibrary=true\n", 27, &p) && p.library == 1 && p.note[0] == 0 &&
                                      strstr(wrong_of("id=a\nlibrary=1\n"), "library: invalid value \"1\", expected true or false") != NULL);
    check("an unknown key gives a note", mod_package_read(typo, strlen(typo), &p) && strstr(p.note, "unknown key \"conflict\", did you mean \"conflicts\"?") != NULL);
    check("wrong needs", wrong_of("id=a\nrequires=b>=1\n")[0] != 0 && wrong_of("id=a\nrequires=b 1.x\n")[0] != 0 && wrong_of("id=a\nrequires=b,\n")[0] != 0 &&
                             wrong_of("id=a\nrequires=b,b\n")[0] != 0 && wrong_of("id=a\nconflicts=b 1\n")[0] != 0 && wrong_of("id=a\nrequires=b,c,d,e,f,g,h,i,j\n")[0] != 0);
    check("a mod that names itself", strstr(wrong_of("id=a\nafter=a\n"), "cannot name itself") != NULL);
    check("a key that is there twice", strstr(wrong_of("id=a\nid=b\n"), "duplicate key \"id\"") != NULL);
    check("two options can have the same keys", wrong_of("[option.a]\ntitle=A\nkind=bool\ndefault=false\n[option.b]\ntitle=B\nkind=text\ndefault=\n")[0] == 0);
    check("an option with a missing key", strcmp(wrong_of("[option.a]\ntitle=A\nkind=int\n"), ":1: [option.a] missing key \"default\"") == 0);
    check("an option with a wrong default", strstr(wrong_of("[option.a]\ntitle=A\ndefault=9\nkind=int\nmax=5\n"), "[option.a] default: invalid value \"9\"") != NULL);
    check("limits of a text", strstr(wrong_of("[option.a]\ntitle=A\ndefault=x\nkind=text\nmax=5\n"), "max: requires kind=int") != NULL);
    check("choices", wrong_of("[option.a]\ntitle=A\ndefault=x\nkind=choice\nchoices=x\n")[0] != 0 && wrong_of("[option.a]\ntitle=A\ndefault=z\nkind=choice\nchoices=x,y\n")[0] != 0);
    check("a section of another kind", strstr(wrong_of("[setting.a]\nlabel=A\n"), "invalid section name \"setting.a\"") != NULL);
    check("the name of an option", wrong_of("[option.A]\n")[0] != 0 && wrong_of("[option.1a]\n")[0] != 0);
}

/* ---- the text in a map file ---- */

static int has_any(const ModTexts *texts)
{
    int i;

    for (i = 0; i < texts->count; i++)
        printf("    %s\n", texts->items[i]);
    return texts->count > 0;
}

/* Let the file of a mod be a map file. */
static void add_map_file(const char *path, const char *records)
{
    add(count == 0 ? "id=demo\nversion=1.0\n" : "id=other\nversion=1.0\n", "");
    snprintf(sources[count - 1].file, sizeof sources[0].file, "C:/game/mods/demo/%s", path);
    sources[count - 1].text = records;
    sources[count - 1].length = strlen(records);
}

static void test_map_file(void)
{
    clear();
    add_map_file("data/building/Bar1.sbb", "[lamp]\ntype=light\nposition=1, 2, 3\n[blue]\ntype=light\nparent=lamp\ncolor=0, 0, 1\n[far]\ntype=light\nlocation=demo:market\n"
                                           "[counter]\ntype=location\nposition=4, 0, 4\nradius=2\n[food]\ntype=shop\nlocation=counter\n"
                                           "[beer]\ntype=placement\nentity=keg\nlocation=counter\n[keg]\ntype=item\nmass=1\nsize=1, 1, 1\n"
                                           "[patch_lamp]\ntype=patch\npatch=lamp\nrange=9\n");
    run();
    check("the names have the file before them", is("demo", "bar1.lamp", "position", "1, 2, 3") && is("demo", "bar1.keg", "mass", "1"));
    check("a thing of a building stands in it", is("demo", "bar1.lamp", "location", "building/Bar1") && is("demo", "bar1.counter", "location", "building/Bar1"));
    check("a thing with a place of its own", is("demo", "bar1.far", "location", "demo:market"));
    check("a name leads first to the same file", is("demo", "bar1.food", "location", "Bar1.counter") && is("demo", "bar1.beer", "entity", "Bar1.keg"));
    check("the parent and the patch of the same file", is("demo", "bar1.blue", "range", "9") && is("demo", "bar1.blue", "color", "0, 0, 1") && !has_any(&resolved->issues));

    clear();
    add_map_file("data/block/lamp.sbl", "[bulb]\ntype=light\nposition=1, 2, 3\n[a b]\ntype=light\n");
    run();
    check("a thing of a block stands in it", resolved->count == 1 && is("demo", "lamp.bulb", "location", "block/lamp"));
    check("a message names the map file", has(&resolved->issues, "demo: data/block/lamp.sbl:4: "));

    clear();
    add_map_file("data/city.sbc", "[lamp]\ntype=light\nposition=1, 2, 3\n[ball]\ntype=placement\nentity=soap\nposition=1, 2\n");
    run();
    check("the city has no file name before the names and no place", is("demo", "lamp", "position", "1, 2, 3") && is("demo", "lamp", "location", NULL) && is("demo", "ball", "entity", "soap"));

    clear();
    add_map_file("data/building/my bar.sbb", "[lamp]\ntype=light\nposition=1, 2, 3\n");
    run();
    check("a file whose name is no name of a mod", resolved->count == 0 && resolved->issues.count == 1);
    memset(sources, 0, sizeof sources);
}

int main(void)
{
    test_plain();
    test_parent();
    test_attachment();
    test_other_mod();
    test_patch();
    test_game();
    test_groups();
    test_conditions();
    test_condition_names();
    test_order();
    test_map_file();
    test_package();
    mod_resolved_free(resolved);
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
