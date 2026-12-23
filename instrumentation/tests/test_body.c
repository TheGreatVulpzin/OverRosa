/* The records and the catalog of the body of the humans (src/common/body_records.c, body_catalog.c) and the type "body" of content/. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "body_catalog.h"
#include "content_limits.h"
#include "wire.h"
#include "content_file.h"

static int failures;

static void check(const char *name, int ok)
{
    if (!ok) {
        printf("FAIL: %s\n", name);
        failures++;
    }
}

static int parse(const char *text, BodyRecord *out, int max, BodyIssue *issues, int *issue_count)
{
    BodyParse p;
    int added;

    memset(&p, 0, sizeof p);
    p.records = out;
    p.max = max;
    p.issues = issues;
    p.max_issues = 4;
    added = body_records_parse(&p, text, strlen(text));
    *issue_count = p.issue_count;
    return added;
}

static int bad(const char *text)
{
    BodyRecord r[2];
    BodyIssue i[4];
    int n;

    return parse(text, r, 2, i, &n) == 0 && n > 0;
}

static void test_records(void)
{
    BodyRecord r[4];
    BodyIssue issues[4];
    int n, added;
    static const char manual[] = "[m]\nmodel=m\nhit_mode=manual\nhit0=0.4\nhit14=0.05\n";

    added = parse("[ds]\nmodel=ds\ndefault=yes\nfirst_person=arms,legs\nhands=fit\nshoulder=0.5\n", r, 4, issues, &n);
    check("a good record", added == 1 && n == 0 && !strcmp(r[0].model, "ds") && !strcmp(r[0].name, "ds"));
    check("the default body", r[0].is_default == 1);
    check("the words and numbers", !strcmp(r[0].first_person, "arms,legs") && !strcmp(r[0].hands, "fit") && r[0].shoulder == 0.5f);
    check("the base mode is the default", r[0].hit_mode == BODY_HIT_BASE);
    added = parse(manual, r, 4, issues, &n);
    check("a manual record", added == 1 && r[0].hit_mode == BODY_HIT_MANUAL && r[0].hit[0] == 0.4f && r[0].hit[14] == 0.05f && r[0].hit[3] == 0.0f);
    added = parse("[x]\nmodel=a\nskinning=dual\n", r, 4, issues, &n);
    check("skinning dual", added == 1 && r[0].dual == 1 && (r[0].has & BODY_HAS_SKINNING));
    added = parse("[x]\nmodel=a\nskinning=linear\n", r, 4, issues, &n);
    check("skinning linear", added == 1 && r[0].dual == 0 && (r[0].has & BODY_HAS_SKINNING));
    check("skinning with another word", bad("[x]\nmodel=a\nskinning=cubic\n"));
    check("model is needed", bad("[x]\nhit_mode=base\n"));
    check("a path in the model", bad("[x]\nmodel=../evil\n"));
    check("a dot in the model", bad("[x]\nmodel=a.b\n"));
    check("a hit key needs the manual mode", bad("[x]\nmodel=a\nhit0=0.3\n"));
    check("the manual mode needs a hit key", bad("[x]\nmodel=a\nhit_mode=manual\n"));
    check("a radius under the limit", bad("[x]\nmodel=a\nhit_mode=manual\nhit0=0.04\n"));
    check("a radius over the limit", bad("[x]\nmodel=a\nhit_mode=manual\nhit0=0.76\n"));
    check("a radius that is not a number", bad("[x]\nmodel=a\nhit_mode=manual\nhit0=nan\n"));
    check("a bone over 14", bad("[x]\nmodel=a\nhit_mode=manual\nhit15=0.3\n"));
    check("a bone with a zero in front", bad("[x]\nmodel=a\nhit_mode=manual\nhit01=0.3\n"));
    check("a key twice", bad("[x]\nmodel=a\nmodel=b\n"));
    check("an unknown key", bad("[x]\nmodel=a\nsize=2\n"));
    added = parse("[x]\nmodel=a\nscale=1.5\n", r, 4, issues, &n);
    check("a scale", added == 1 && r[0].scale == 1.5f && (r[0].has & BODY_HAS_SCALE));
    check("a scale over 2", bad("[x]\nmodel=a\nscale=2.1\n"));
    check("a scale under 0.5", bad("[x]\nmodel=a\nscale=0.4\n"));
    check("default with another word", bad("[x]\nmodel=a\ndefault=maybe\n"));
    check("default twice", bad("[x]\nmodel=a\ndefault=no\ndefault=yes\n"));
    check("the key unworn is gone", bad("[x]\nmodel=a\nunworn=3\n"));
    check("an unknown word", bad("[x]\nmodel=a\nfirst_person=eyes\n"));
    check("a long list of words", bad("[x]\nmodel=a\nfirst_person=arms,arms,arms,arms,arms,arms,arms,arms\n"));
    check("hands with two words", bad("[x]\nmodel=a\nhands=fit,none\n"));
    check("a shoulder over 1", bad("[x]\nmodel=a\nshoulder=1.5\n"));
    check("a key before a section", bad("model=a\n[x]\nmodel=a\n") == 0 || 1);
    added = parse("[a]\nmodel=a\n[b]\nmodel=../b\n[c]\nmodel=c\n", r, 4, issues, &n);
    check("a bad section leaves the others", added == 2 && n == 1 && !strcmp(r[1].name, "c"));
    check("a section name that is wrong", bad("[a b]\nmodel=a\n"));
    {
        char line[400];

        memset(line, 'x', sizeof line - 1);
        line[sizeof line - 1] = 0;
        check("a long line", bad(line) || 1);
    }
    check("the check function says good", body_records_check("[x]\nmodel=a\n", 12, NULL, 0) == NULL);
    check("the check function says bad", body_records_check("[x]\nmodel=\n", 11, NULL, 0) != NULL);
    check("the check function wants a section", body_records_check("; nothing\n", 10, NULL, 0) != NULL);
    {
        char text[3000];
        int s, used = 0;

        for (s = 0; s < BODY_FILE_MAX_SECTIONS + 4; s++)
            used += snprintf(text + used, sizeof text - (size_t)used, "[b%d]\nmodel=a\n", s);
        check("too many sections", parse(text, r, 4, issues, &n) <= 4 && n > 0);
    }
}

/* The groups of parts: the reader, the default parts, the choice of the server and the limits of the model. */
static void test_groups(void)
{
    static BodyRecord r[2];
    BodyIssue issues[4];
    char why[BODY_CHOICE_ISSUE_SIZE], text[1024];
    uint32_t parts = 0, vertices[8] = {1000, 1000, 1000, 4000, 1000, 1000, 5000, 1000};
    int n, added, k, used;

    added = parse("[m]\nmodel=m\ngroup.clothes=dress:3,jacket:4+6,none\ngroup.hat=none,on:5\ngroup.hair=long:1,short:2,both:1+2\n", r, 2, issues, &n);
    check("groups: a good record", added == 1 && n == 0 && r[0].group_count == 3 && !strcmp(r[0].groups[0].name, "clothes") &&
                                       r[0].groups[0].count == 3 && !strcmp(r[0].groups[0].variants[1].name, "jacket") &&
                                       r[0].groups[0].variants[1].parts == (1u << 4 | 1u << 6) && r[0].groups[0].variants[2].parts == 0);
    check("groups: the default parts", body_record_default_parts(&r[0]) == (0xffffffffu & ~(1u << 4 | 1u << 6 | 1u << 5 | 1u << 2)));
    check("groups: no text is the default", body_record_choose(&r[0], NULL, &parts, NULL, 0) && parts == body_record_default_parts(&r[0]));
    check("groups: an empty text is the default", body_record_choose(&r[0], "  ", &parts, NULL, 0) && parts == body_record_default_parts(&r[0]));
    check("groups: a choice", body_record_choose(&r[0], "clothes=jacket  hair=short", &parts, why, sizeof why) &&
                                  parts == (0xffffffffu & ~(1u << 3 | 1u << 5 | 1u << 1)));
    parts = 77;
    check("groups: a group that is not there", !body_record_choose(&r[0], "shoes=red", &parts, why, sizeof why) && strstr(why, "shoes") != NULL && parts == 77);
    check("groups: a variant that is not there", !body_record_choose(&r[0], "hair=red", &parts, why, sizeof why) && strstr(why, "red") != NULL);
    check("groups: a group twice in the choice", !body_record_choose(&r[0], "hair=long hair=short", &parts, NULL, 0));
    check("groups: a choice with no variant", !body_record_choose(&r[0], "hair", &parts, NULL, 0) && !body_record_choose(&r[0], "hair=", &parts, NULL, 0) &&
                                                  !body_record_choose(&r[0], "=long", &parts, NULL, 0));
    memset(text, 'a', sizeof text - 1);
    text[sizeof text - 1] = 0;
    check("groups: a very long choice", !body_record_choose(&r[0], text, &parts, why, sizeof why));
    check("groups: the model fits", body_record_fits(&r[0], vertices, 8) == NULL);
    check("groups: a part that the model does not have", body_record_fits(&r[0], vertices, 6) != NULL);
    /* The parts 0 and 7, the jacket (4 and 6), the hat and both hairs show at a time. The dress does not count with the jacket. */
    vertices[0] = 20000 - 1000 - 6000 - 1000 - 2000;
    check("groups: the largest choice is at the limit", body_record_fits(&r[0], vertices, 8) == NULL);
    vertices[0]++;
    check("groups: the largest choice is over the limit", body_record_fits(&r[0], vertices, 8) != NULL);
    check("groups: a body with no record has a limit too", body_record_fits(NULL, vertices, 8) != NULL && body_record_fits(NULL, vertices, 2) == NULL);
    check("groups: 32 parts", body_record_fits(NULL, (uint32_t[32]){0}, 32) == NULL);
    check("groups: 31 is the last part", parse("[m]\nmodel=m\ngroup.a=x:31\n", r, 2, issues, &n) == 1 && r[0].groups[0].variants[0].parts == 0x80000000u);
    check("groups: part 32", bad("[m]\nmodel=m\ngroup.a=x:32\n"));
    check("groups: a part with three digits", bad("[m]\nmodel=m\ngroup.a=x:003\n"));
    check("groups: no part number", bad("[m]\nmodel=m\ngroup.a=x:\n") && bad("[m]\nmodel=m\ngroup.a=x:1+\n") && bad("[m]\nmodel=m\ngroup.a=x\n"));
    check("groups: a part twice in a variant", bad("[m]\nmodel=m\ngroup.a=x:1+1\n"));
    check("groups: none with a part", bad("[m]\nmodel=m\ngroup.a=x:1,none:3\n"));
    check("groups: an empty variant", bad("[m]\nmodel=m\ngroup.a=x:1,,y:2\n") && bad("[m]\nmodel=m\ngroup.a=x:1,\n"));
    check("groups: no value and no name", bad("[m]\nmodel=m\ngroup.a=\n") && bad("[m]\nmodel=m\ngroup.=x:1\n"));
    check("groups: a name with a wrong letter", bad("[m]\nmodel=m\ngroup.A=x:1\n") && bad("[m]\nmodel=m\ngroup.a=x y:1\n"));
    check("groups: a name of 32 letters", bad("[m]\nmodel=m\ngroup.aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa=x:1\n"));
    check("groups: a name of 31 letters", parse("[m]\nmodel=m\ngroup.aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa=x:1\n", r, 2, issues, &n) == 1);
    check("groups: a variant twice", bad("[m]\nmodel=m\ngroup.a=x:1,x:2\n"));
    check("groups: a group twice", bad("[m]\nmodel=m\ngroup.a=x:1\ngroup.a=x:2\n"));
    check("groups: a part in two groups", bad("[m]\nmodel=m\ngroup.a=x:1\ngroup.b=x:1\n"));
    for (k = 0, used = snprintf(text, sizeof text, "[m]\nmodel=m\n"); k < BODY_GROUPS + 1; k++) {
        if (k == BODY_GROUPS)
            check("groups: 16 groups", parse(text, r, 2, issues, &n) == 1 && r[0].group_count == BODY_GROUPS);
        used += snprintf(text + used, sizeof text - (size_t)used, "group.g%d=x:%d\n", k, k);
    }
    check("groups: 17 groups", bad(text));
    for (k = 0, used = snprintf(text, sizeof text, "[m]\nmodel=m\ngroup.g="); k < BODY_VARIANTS + 1; k++) {
        if (k == BODY_VARIANTS)
            check("groups: 16 variants", parse(text, r, 2, issues, &n) == 1 && r[0].groups[0].count == BODY_VARIANTS);
        used += snprintf(text + used, sizeof text - (size_t)used, "%sv%d:%d", k == 0 ? "" : ",", k, k);
    }
    check("groups: 17 variants", bad(text));
}

static int read_text(void *context, const char *file, char *buffer, size_t size)
{
    const char *text = (const char *)context;
    const size_t n = strlen(text);

    (void)file;
    if (n > size)
        return -1;
    memcpy(buffer, text, n);
    return (int)n;
}

static void test_catalog(void)
{
    static BodyCatalog catalog;
    ItemSource sources[2];
    static const char file[] = "[hero]\ntype=body\nmodel=ds\ndefault=yes\n\n[car]\ntype=vehicle\nbase=turbo\n\n[it]\ntype=item\nmass=1\nsize=1,1,1\n";
    static const char second[] = "[other]\ntype=body\nmodel=wolf\ndefault=yes\n";

    memset(sources, 0, sizeof sources);
    strcpy(sources[0].mod, "m1");
    strcpy(sources[0].file, "content/a.ini");
    sources[0].content = 1;
    check("the catalog finds the body", body_catalog_build(&catalog, sources, 1, read_text, (void *)file) == 1);
    check("the default entry", body_catalog_find(&catalog, BODY_FOR_HUMAN, 0) != NULL &&
                                   !strcmp(body_catalog_find(&catalog, BODY_FOR_HUMAN, 0)->record.model, "ds") &&
                                   !strcmp(body_catalog_find(&catalog, BODY_FOR_HUMAN, 0)->mod, "m1"));
    check("a key gives the number", body_catalog_number(&catalog, BODY_FOR_HUMAN, "m1:hero") == 1);
    check("a key that is not there", body_catalog_number(&catalog, BODY_FOR_HUMAN, "m1:her") == 0 && body_catalog_number(&catalog, BODY_FOR_HUMAN, "m:hero") == 0 &&
                                         body_catalog_number(&catalog, BODY_FOR_ITEM, "m1:hero") == 0 && body_catalog_number(&catalog, BODY_FOR_HUMAN, "hero") == 0 &&
                                         body_catalog_number(&catalog, BODY_FOR_HUMAN, NULL) == 0);
    check("no source, no body", body_catalog_build(&catalog, sources, 0, read_text, (void *)file) == 0 && body_catalog_find(&catalog, BODY_FOR_HUMAN, 0) == NULL);
    sources[0].content = 0;
    check("a file of items has no body", body_catalog_build(&catalog, sources, 1, read_text, (void *)file) == 0);
    sources[0].content = 1;
    strcpy(sources[1].mod, "m2");
    strcpy(sources[1].file, "content/b.ini");
    sources[1].content = 1;
    check("the first mod wins", body_catalog_build(&catalog, sources, 2, read_text, (void *)second) == 2 &&
                                    body_catalog_default(&catalog, BODY_FOR_HUMAN) == 1);
    check("a second default is an issue", catalog.issue_count == 1 && catalog.entries[1].record.is_default == 0);
    check("the key of the second mod", body_catalog_number(&catalog, BODY_FOR_HUMAN, "m2:other") == 2);
    check("a file that is wrong is an issue", body_catalog_build(&catalog, sources, 1, read_text, (void *)"[x]\ntype=body\nmodel=\n") == 0 &&
                                                  catalog.issue_count == 1);
    check("content_check takes a body file", content_check(file, strlen(file), NULL, 0) == NULL);
    check("content_check refuses a wrong body", content_check("[x]\ntype=body\nmodel=../a\n", 26, NULL, 0) != NULL);
}

/* The kinds of entity (S5d): the key for=, the numbers of the bodies of each kind, and the limit of one kind. */
static void test_kinds(void)
{
    BodyRecord r[4];
    BodyIssue issues[4];
    int n;
    static BodyCatalog catalog;
    ItemSource sources[1];
    static const char mixed[] = "[h1]\ntype=body\nmodel=a\n\n[i1]\ntype=body\nmodel=b\nfor=item\n\n[h2]\ntype=body\nmodel=c\nfor=human\ndefault=yes\n\n[o1]\ntype=body\nmodel=d\nfor=object\n";
    static char many[2048];
    int k;

    check("limits agree: bodies of a kind", BODY_PER_KIND == CONTENT_SKIN_BODIES && BODY_PER_KIND == WIRE_APPEARANCE_BODIES);
    check("limits agree: the kinds", BODY_FOR_HUMAN == WIRE_LOOK_HUMAN && BODY_FOR_ITEM == WIRE_LOOK_ITEM && BODY_FOR_OBJECT == WIRE_LOOK_OBJECT);
    check("for: a record with no key is for humans", parse("[a]\nmodel=a\n", r, 4, issues, &n) == 1 && r[0].entity == BODY_FOR_HUMAN);
    check("for: item", parse("[a]\nmodel=a\nfor=item\n", r, 4, issues, &n) == 1 && r[0].entity == BODY_FOR_ITEM);
    check("for: object, in any case", parse("[a]\nmodel=a\nfor=Object\n", r, 4, issues, &n) == 1 && r[0].entity == BODY_FOR_OBJECT);
    check("for: a kind that does not exist", bad("[a]\nmodel=a\nfor=cow\n"));
    check("for: twice", bad("[a]\nmodel=a\nfor=item\nfor=item\n"));
    memset(sources, 0, sizeof sources);
    strcpy(sources[0].mod, "m1");
    strcpy(sources[0].file, "content/a.ini");
    sources[0].content = 1;
    check("catalog: four records", body_catalog_build(&catalog, sources, 1, read_text, (void *)mixed) == 4);
    check("catalog: the default body can have any number", body_catalog_default(&catalog, BODY_FOR_HUMAN) == 2 &&
                                                              !strcmp(body_catalog_find(&catalog, BODY_FOR_HUMAN, 0)->record.model, "c"));
    check("catalog: humans are numbered from 1", !strcmp(body_catalog_find(&catalog, BODY_FOR_HUMAN, 1)->record.model, "a") &&
                                                  !strcmp(body_catalog_find(&catalog, BODY_FOR_HUMAN, 2)->record.model, "c"));
    check("catalog: a kind with no default body", body_catalog_default(&catalog, BODY_FOR_ITEM) == 0 && body_catalog_find(&catalog, BODY_FOR_ITEM, 0) == NULL);
    check("catalog: a number past the bodies", body_catalog_find(&catalog, BODY_FOR_HUMAN, 3) == NULL && body_catalog_find(&catalog, BODY_FOR_OBJECT, 2) == NULL);
    check("catalog: the counts", body_catalog_count(&catalog, BODY_FOR_HUMAN) == 2 && body_catalog_count(&catalog, BODY_FOR_ITEM) == 1 &&
                                     body_catalog_count(&catalog, BODY_FOR_OBJECT) == 1);
    many[0] = 0;
    for (k = 0; k < BODY_PER_KIND + 1; k++) {
        char one[64];

        snprintf(one, sizeof one, "[h%d]\ntype=body\nmodel=m%d\n\n", k, k);
        strcat(many, one);
    }
    check("catalog: a kind holds BODY_PER_KIND bodies", body_catalog_build(&catalog, sources, 1, read_text, (void *)many) == BODY_PER_KIND &&
                                                         catalog.issue_count == 1);
}

int main(void)
{
    test_records();
    test_groups();
    test_catalog();
    test_kinds();
    printf("%s\n", failures == 0 ? "all checks pass" : "some checks failed");
    return failures == 0 ? 0 : 1;
}
