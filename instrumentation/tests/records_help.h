/* Helpers of the tests of the records: the check of one file on its own, and the records file of a few files of content/. */
#ifndef SR_RECORDS_HELP_H
#define SR_RECORDS_HELP_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/mod_build.h"
#include "../../src/common/mod_message.h"

#if defined(__GNUC__)
#define RECORDS_HELPER __attribute__((unused)) static
#else
#define RECORDS_HELPER static
#pragma warning(disable : 4505) /* a test does not use every helper */
#endif

/* Read every section of a file, each with the reader of its type. Return NULL when all are good, else what is wrong. "why" gets the text of the
 * first issue, and it can be NULL. */
RECORDS_HELPER const char *records_check(const char *text, size_t length, char *why, size_t why_size)
{
    int t, records = 0, issues = 0;

    for (t = 0; t < mod_type_count(); t++) {
        const ModType *type = mod_type_at(t);
        ModIssue first;
        ModParse parse = {0};
        int added;

        parse.max = type->max_sections;
        parse.records = malloc((size_t)parse.max * type->record_size);
        parse.issues = &first;
        parse.max_issues = 1;
        if (parse.records == NULL)
            return "out of memory";
        added = mod_records_parse(type, &parse, text, length);
        free(parse.records);
        records += added > 0 ? added : 0;
        if (issues == 0 && parse.issue_count > 0 && why != NULL)
            message_line(why, why_size, first.line, first.section, first.text);
        issues += parse.issue_count;
    }
    return issues > 0 ? "invalid section" : records == 0 ? "file has no sections" : NULL;
}

/* The files of a test. The mod.ini of each mod has only the keys that it needs. */
typedef struct RecordsDisk {
    ModReadFn read;
    void *context;
} RecordsDisk;

RECORDS_HELPER int records_disk_read(void *context, const char *file, char *buffer, size_t size)
{
    const RecordsDisk *disk = context;

    if (strncmp(file, "mod.ini of ", 11) == 0)
        return snprintf(buffer, size, "id=%s\nname=Test\nversion=1\nformat=2\n", file + 11);
    return disk->read(disk->context, file, buffer, size);
}

/* The last build. A test reads its issues. */
static ModBuild *records_last;

/* Build the records file of the files "sources". With RECORDS_LOG in the environment the issues go to the output. The mods are in the order of their first file. The result stays until the next call. */
RECORDS_HELPER const ModBuild *records_build(const ModSource *sources, int count, ModReadFn read, void *context)
{
    static const ModBuild nothing = {0};
    static ModSource mods[8];
    RecordsDisk disk = {read, context};
    ModBuildInput input = {0};
    int s, m;

    for (s = 0; s < count; s++) {
        for (m = 0; m < input.mod_count && strcmp(mods[m].mod, sources[s].mod) != 0; m++)
            ;
        if (m < input.mod_count || m == 8)
            continue;
        strcpy(mods[m].mod, sources[s].mod);
        snprintf(mods[m].file, sizeof mods[m].file, "mod.ini of %s", sources[s].mod);
        input.mod_count++;
    }
    input.mods = mods;
    input.sources = sources;
    input.source_count = count;
    input.read = records_disk_read;
    input.context = &disk;
    mod_build_free(records_last);
    records_last = mod_build(&input);
    if (records_last != NULL && getenv("RECORDS_LOG") != NULL) {
        for (s = 0; s < records_last->issues.count; s++)
            printf("  issue: %s\n", records_last->issues.items[s]);
        for (s = 0; s < records_last->warnings.count; s++)
            printf("  warning: %s\n", records_last->warnings.items[s]);
    }
    return records_last != NULL ? records_last : &nothing;
}

#endif /* SR_RECORDS_HELP_H */
