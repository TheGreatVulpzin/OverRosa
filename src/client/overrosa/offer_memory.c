/* "Remember my choice". See offer_memory.h. */
#include "offer_memory.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sha256.h"

#define MEMORY_FILE_MAX 8192
/* A line is the key, a space, 8 hex digits of the choice (one bit for each mod) and a new line. Files of versions with
 * 2 digits (at most 8 mods) are still read. */
#define LINE_SIZE 74

static CacheFs fs;
static char path[200];

void offer_memory_init(const CacheFs *disk, const char *file)
{
    memset(&fs, 0, sizeof fs);
    path[0] = 0;
    if (disk == NULL || file == NULL || strlen(file) >= sizeof path || disk->read == NULL || disk->write_atomic == NULL)
        return;
    fs = *disk;
    strcpy(path, file);
}

static void add_text(Sha256 *hash, const char *text)
{
    sha256_add(hash, text, strlen(text));
    sha256_add(hash, "\n", 1);
}

void offer_memory_key(const Offer *offer, char key[65])
{
    Sha256 hash;
    uint8_t digest[32];
    int m, f;
    char number[24];

    sha256_start(&hash);
    add_text(&hash, "overrosa offer 1");
    for (m = 0; m < offer->mod_count; m++) {
        const OfferMod *mod = &offer->mods[m];

        add_text(&hash, mod->id);
        add_text(&hash, mod->version);
        add_text(&hash, mod->required ? "required" : "optional");
        add_text(&hash, mod->sim ? "sim" : "cosmetic");
        for (f = 0; f < mod->file_count; f++) {
            add_text(&hash, mod->files[f].path);
            add_text(&hash, mod->files[f].sha256);
            snprintf(number, sizeof number, "%u", (unsigned)mod->files[f].size);
            add_text(&hash, number);
        }
        add_text(&hash, "end");
    }
    if (offer->records.size > 0) {
        add_text(&hash, "records");
        add_text(&hash, offer->records.sha256);
    }
    sha256_finish(&hash, digest);
    sha256_hex(digest, key);
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return -1;
}

typedef struct Record {
    char key[65];
    uint32_t bits;
} Record;

/* Read the file. A line that is not exactly a record is dropped. Return the number of records. */
static int read_records(Record *records)
{
    unsigned char *data;
    size_t size = 0, at = 0;
    int count = 0;

    if (fs.read == NULL || path[0] == 0)
        return 0;
    data = fs.read(fs.context, path, MEMORY_FILE_MAX, &size);
    if (data == NULL)
        return 0;
    while (at < size && count < OFFER_MEMORY_MAX) {
        size_t end = at, i, digits;
        uint32_t bits = 0;
        int good = 1;

        while (end < size && data[end] != '\n')
            end++;
        digits = end - at > 65 ? end - at - 65 : 0;
        if ((digits == 2 || digits == 8) && data[at + 64] == ' ') {
            for (i = 0; i < 64; i++)
                if (hex_digit((char)data[at + i]) < 0)
                    good = 0;
            for (i = 0; i < digits; i++) {
                int digit = hex_digit((char)data[at + 65 + i]);

                if (digit < 0)
                    good = 0;
                else
                    bits = bits * 16 + (uint32_t)digit;
            }
            if (good) {
                memcpy(records[count].key, data + at, 64);
                records[count].key[64] = 0;
                records[count].bits = bits;
                count++;
            }
        }
        at = end + 1;
    }
    free(data);
    return count;
}

static int write_records(const Record *records, int count)
{
    char *text = malloc((size_t)count * LINE_SIZE + 1);
    size_t used = 0;
    int i, ok;

    if (text == NULL)
        return 0;
    for (i = 0; i < count; i++)
        used += (size_t)snprintf(text + used, LINE_SIZE + 1, "%s %08x\n", records[i].key, (unsigned)records[i].bits);
    ok = fs.write_atomic(fs.context, path, text, used);
    free(text);
    return ok;
}

static int key_ok(const char *key)
{
    int i;

    if (key == NULL || strlen(key) != 64)
        return 0;
    for (i = 0; i < 64; i++)
        if (hex_digit(key[i]) < 0)
            return 0;
    return 1;
}

int offer_memory_find(const Offer *offer, const char key[65], SessionChoice *choice)
{
    Record records[OFFER_MEMORY_MAX];
    int count, i, m;
    SessionChoice found;

    if (!key_ok(key))
        return 0;
    count = read_records(records);
    for (i = 0; i < count; i++) {
        if (strcmp(records[i].key, key) != 0)
            continue;
        memset(&found, 0, sizeof found);
        for (m = 0; m < offer->mod_count && m < OFFER_MAX_MODS; m++)
            found.take[m] = (records[i].bits >> m) & 1;
        /* A mod that is not in the offer cannot be in the choice. A record from a file that was edited by
         * hand may hold bits above the mods: it is not used. */
        if (offer->mod_count < 32 && (records[i].bits >> offer->mod_count) != 0)
            return 0;
        if (!session_choice_ok(offer, &found))
            return 0;
        *choice = found;
        return 1;
    }
    return 0;
}

int offer_memory_store(const char key[65], const SessionChoice *choice, int mod_count)
{
    Record records[OFFER_MEMORY_MAX];
    int count, i, kept = 0, m;
    uint32_t bits = 0;

    if (!key_ok(key) || choice == NULL || mod_count < 1 || mod_count > OFFER_MAX_MODS || fs.write_atomic == NULL)
        return 0;
    for (m = 0; m < mod_count; m++)
        if (choice->take[m])
            bits |= (uint32_t)1 << m;
    count = read_records(records);
    /* The same key moves to the end. */
    for (i = 0; i < count; i++)
        if (strcmp(records[i].key, key) != 0)
            records[kept++] = records[i];
    if (kept >= OFFER_MEMORY_MAX) {
        memmove(records, records + 1, sizeof records[0] * (size_t)(kept - 1));
        kept--;
    }
    strcpy(records[kept].key, key);
    records[kept].bits = bits;
    kept++;
    return write_records(records, kept);
}

void offer_memory_forget(const char key[65])
{
    Record records[OFFER_MEMORY_MAX];
    int count, i, kept = 0;

    if (!key_ok(key) || fs.write_atomic == NULL)
        return;
    count = read_records(records);
    for (i = 0; i < count; i++)
        if (strcmp(records[i].key, key) != 0)
            records[kept++] = records[i];
    if (kept != count)
        write_records(records, kept);
}
