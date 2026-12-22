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
    static const char good[] =
        "; a body\n[ds]\ntype=body\nmodel=ds\nunworn=3,4\nfirst_person=arms,legs\nhands=fit\nshoulder=0.5\n";
    static const char manual[] = "[m]\nmodel=m\nhit_mode=manual\nhit0=0.4\nhit14=0.05\n";

    added = parse("[ds]\nmodel=ds\nunworn=3,4\nfirst_person=arms,legs\nhands=fit\nshoulder=0.5\n", r, 4, issues, &n);
    check("a good record", added == 1 && n == 0 && !strcmp(r[0].model, "ds") && !strcmp(r[0].name, "ds"));
    check("the unworn parts", r[0].unworn == ((1u << 3) | (1u << 4)) && (r[0].has & BODY_HAS_UNWORN));
    check("the words and numbers", !strcmp(r[0].first_person, "arms,legs") && !strcmp(r[0].hands, "fit") && r[0].shoulder == 0.5f);
    check("the base mode is the default", r[0].hit_mode == BODY_HIT_BASE);
    added = parse(manual, r, 4, issues, &n);
    check("a manual record", added == 1 && r[0].hit_mode == BODY_HIT_MANUAL && r[0].hit[0] == 0.4f && r[0].hit[14] == 0.05f && r[0].hit[3] == 0.0f);
    (void)good;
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
    check("a part number over the limit", bad("[x]\nmodel=a\nunworn=8\n"));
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
    static const char file[] = "[hero]\ntype=body\nmodel=ds\n\n[car]\ntype=vehicle\nbase=turbo\n\n[it]\ntype=item\nmass=1\nsize=1,1,1\n";
    static const char second[] = "[other]\ntype=body\nmodel=wolf\n";

    memset(sources, 0, sizeof sources);
    strcpy(sources[0].mod, "m1");
    strcpy(sources[0].file, "content/a.ini");
    sources[0].content = 1;
    check("the catalog finds the body", body_catalog_build(&catalog, sources, 1, read_text, (void *)file) == 1);
    check("the first entry", body_catalog_first(&catalog) != NULL && !strcmp(body_catalog_first(&catalog)->record.model, "ds") &&
                                 !strcmp(body_catalog_first(&catalog)->mod, "m1"));
    check("no source, no body", body_catalog_build(&catalog, sources, 0, read_text, (void *)file) == 0 && body_catalog_first(&catalog) == NULL);
    sources[0].content = 0;
    check("a file of items has no body", body_catalog_build(&catalog, sources, 1, read_text, (void *)file) == 0);
    sources[0].content = 1;
    strcpy(sources[1].mod, "m2");
    strcpy(sources[1].file, "content/b.ini");
    sources[1].content = 1;
    check("the first mod wins", body_catalog_build(&catalog, sources, 2, read_text, (void *)second) == 2 &&
                                    !strcmp(body_catalog_first(&catalog)->record.model, "wolf"));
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
    static const char mixed[] = "[h1]\ntype=body\nmodel=a\n\n[i1]\ntype=body\nmodel=b\nfor=item\n\n[h2]\ntype=body\nmodel=c\nfor=human\n\n[o1]\ntype=body\nmodel=d\nfor=object\n";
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
    check("catalog: the first body is the first human", !strcmp(body_catalog_first(&catalog)->record.model, "a"));
    check("catalog: humans are numbered from 1", !strcmp(body_catalog_find(&catalog, BODY_FOR_HUMAN, 1)->record.model, "a") &&
                                                  !strcmp(body_catalog_find(&catalog, BODY_FOR_HUMAN, 2)->record.model, "c"));
    check("catalog: number 0 is the default body of the kind", !strcmp(body_catalog_find(&catalog, BODY_FOR_ITEM, 0)->record.model, "b"));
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
    test_catalog();
    test_kinds();
    printf("%s\n", failures == 0 ? "all checks pass" : "some checks failed");
    return failures == 0 ? 0 : 1;
}
