/* The reader of an offer.
 *
 * The offer comes from a server, so the reader trusts nothing. It reads the JSON text once, with
 * a limit on the length, on the depth, on each count and on each text. It knows the fields of
 * docs/protocol.md and skips the others (with the same depth limit). It refuses the whole offer
 * for the first thing that breaks a rule, and then frees what it made.
 */
#include "offer.h"

#include <stdlib.h>
#include <string.h>

#include "asset_slots.h"
#include "files.h"

typedef struct Parser {
    const char *at;
    const char *end;
    int depth;
    OfferError error;
} Parser;

#define FAIL(parser, code) ((parser)->error = (parser)->error ? (parser)->error : (code), 0)

OfferLimits offer_default_limits(void)
{
    OfferLimits limits;

    limits.api = 1;
    limits.file = 16u * 1024u * 1024u;
    limits.mod = 64u * 1024u * 1024u;
    limits.total = 256ull * 1024ull * 1024ull;
    return limits;
}

static void skip_space(Parser *p)
{
    while (p->at < p->end && (*p->at == ' ' || *p->at == '\t' || *p->at == '\n' || *p->at == '\r'))
        p->at++;
}

static int expect(Parser *p, char c)
{
    skip_space(p);
    if (p->at >= p->end || *p->at != c)
        return FAIL(p, OFFER_ERR_SYNTAX);
    p->at++;
    return 1;
}

static int peek(Parser *p, char c)
{
    skip_space(p);
    return p->at < p->end && *p->at == c;
}

/* Say if the bytes are valid UTF-8 (no overlong forms, no surrogates, nothing above U+10FFFF). */
static int utf8_ok(const unsigned char *s)
{
    while (*s) {
        unsigned c = *s;
        unsigned need = 0, min = 0, value = 0;

        if (c < 0x80) {
            s++;
            continue;
        }
        if (c >= 0xc2 && c <= 0xdf) { need = 1; min = 0x80; value = c & 0x1f; }
        else if (c >= 0xe0 && c <= 0xef) { need = 2; min = 0x800; value = c & 0x0f; }
        else if (c >= 0xf0 && c <= 0xf4) { need = 3; min = 0x10000; value = c & 0x07; }
        else return 0;
        s++;
        while (need--) {
            if ((*s & 0xc0) != 0x80)
                return 0;
            value = (value << 6) | (*s & 0x3f);
            s++;
        }
        if (value < min || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
            return 0;
    }
    return 1;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

/* Read a JSON string into out (at most cap - 1 bytes, then a 0). A longer string, a control
 * character, an unknown escape and a bad UTF-8 text refuse the offer. A \u escape for a surrogate
 * is refused. When out is NULL the string is only skipped. */
static int parse_string(Parser *p, char *out, size_t cap)
{
    size_t length = 0;

    if (!expect(p, '"'))
        return 0;
    for (;;) {
        unsigned char c;
        unsigned value = 0;

        if (p->at >= p->end)
            return FAIL(p, OFFER_ERR_SYNTAX);
        c = (unsigned char)*p->at++;
        if (c == '"')
            break;
        if (c < 0x20)
            return FAIL(p, OFFER_ERR_SYNTAX);
        if (c == '\\') {
            if (p->at >= p->end)
                return FAIL(p, OFFER_ERR_SYNTAX);
            c = (unsigned char)*p->at++;
            if (c == '"' || c == '\\' || c == '/')
                value = c;
            else if (c == 'n') value = '\n';
            else if (c == 't') value = '\t';
            else if (c == 'r') value = '\r';
            else if (c == 'b') value = '\b';
            else if (c == 'f') value = '\f';
            else if (c == 'u') {
                int i;

                if (p->end - p->at < 4)
                    return FAIL(p, OFFER_ERR_SYNTAX);
                for (i = 0; i < 4; i++) {
                    int digit = hex_value(p->at[i]);

                    if (digit < 0)
                        return FAIL(p, OFFER_ERR_SYNTAX);
                    value = value * 16 + (unsigned)digit;
                }
                p->at += 4;
                if (value >= 0xd800 && value <= 0xdfff)
                    return FAIL(p, OFFER_ERR_SYNTAX);
            } else
                return FAIL(p, OFFER_ERR_SYNTAX);
            if (value == 0)
                return FAIL(p, OFFER_ERR_SYNTAX);
            if (out != NULL) {
                /* Write the value as UTF-8. */
                unsigned char bytes[4];
                size_t n, k;

                if (value < 0x80) { bytes[0] = (unsigned char)value; n = 1; }
                else if (value < 0x800) { bytes[0] = (unsigned char)(0xc0 | value >> 6); bytes[1] = (unsigned char)(0x80 | (value & 0x3f)); n = 2; }
                else { bytes[0] = (unsigned char)(0xe0 | value >> 12); bytes[1] = (unsigned char)(0x80 | ((value >> 6) & 0x3f)); bytes[2] = (unsigned char)(0x80 | (value & 0x3f)); n = 3; }
                if (length + n >= cap)
                    return FAIL(p, OFFER_ERR_FIELD);
                for (k = 0; k < n; k++)
                    out[length++] = (char)bytes[k];
            }
            continue;
        }
        if (out != NULL) {
            if (length + 1 >= cap)
                return FAIL(p, OFFER_ERR_FIELD);
            out[length++] = (char)c;
        }
    }
    if (out != NULL) {
        out[length] = 0;
        if (!utf8_ok((const unsigned char *)out))
            return FAIL(p, OFFER_ERR_SYNTAX);
    }
    return 1;
}

/* A whole number with no sign, fraction or exponent, at most max. */
static int parse_uint(Parser *p, uint64_t *out, uint64_t max)
{
    uint64_t value = 0;
    int digits = 0;

    skip_space(p);
    if (p->at >= p->end || *p->at < '0' || *p->at > '9')
        return FAIL(p, OFFER_ERR_FIELD);
    if (*p->at == '0' && p->at + 1 < p->end && p->at[1] >= '0' && p->at[1] <= '9')
        return FAIL(p, OFFER_ERR_SYNTAX);
    while (p->at < p->end && *p->at >= '0' && *p->at <= '9') {
        if (++digits > 19)
            return FAIL(p, OFFER_ERR_LIMIT);
        value = value * 10 + (uint64_t)(*p->at - '0');
        p->at++;
    }
    if (p->at < p->end && (*p->at == '.' || *p->at == 'e' || *p->at == 'E'))
        return FAIL(p, OFFER_ERR_FIELD);
    if (value > max)
        return FAIL(p, OFFER_ERR_LIMIT);
    *out = value;
    return 1;
}

static int parse_bool(Parser *p, int *out)
{
    skip_space(p);
    if (p->end - p->at >= 4 && memcmp(p->at, "true", 4) == 0) {
        p->at += 4;
        *out = 1;
        return 1;
    }
    if (p->end - p->at >= 5 && memcmp(p->at, "false", 5) == 0) {
        p->at += 5;
        *out = 0;
        return 1;
    }
    return FAIL(p, OFFER_ERR_FIELD);
}

static int skip_value(Parser *p);

/* Skip an array or an object, with the depth limit. */
static int skip_container(Parser *p, char open, char close)
{
    int first = 1;

    if (++p->depth > OFFER_MAX_DEPTH)
        return FAIL(p, OFFER_ERR_DEPTH);
    if (!expect(p, open))
        return 0;
    for (;;) {
        if (peek(p, close)) {
            p->at++;
            break;
        }
        if (!first && !expect(p, ','))
            return 0;
        first = 0;
        if (open == '{') {
            if (!parse_string(p, NULL, 0) || !expect(p, ':'))
                return 0;
        }
        if (!skip_value(p))
            return 0;
    }
    p->depth--;
    return 1;
}

/* Skip any JSON value. */
static int skip_value(Parser *p)
{
    skip_space(p);
    if (p->at >= p->end)
        return FAIL(p, OFFER_ERR_SYNTAX);
    if (*p->at == '"')
        return parse_string(p, NULL, 0);
    if (*p->at == '{')
        return skip_container(p, '{', '}');
    if (*p->at == '[')
        return skip_container(p, '[', ']');
    if (p->end - p->at >= 4 && memcmp(p->at, "true", 4) == 0) { p->at += 4; return 1; }
    if (p->end - p->at >= 5 && memcmp(p->at, "false", 5) == 0) { p->at += 5; return 1; }
    if (p->end - p->at >= 4 && memcmp(p->at, "null", 4) == 0) { p->at += 4; return 1; }
    if (*p->at == '-' || (*p->at >= '0' && *p->at <= '9')) {
        int digits = 0;

        if (*p->at == '-')
            p->at++;
        while (p->at < p->end && ((*p->at >= '0' && *p->at <= '9') || *p->at == '.' || *p->at == 'e' ||
                                  *p->at == 'E' || *p->at == '+' || *p->at == '-')) {
            if (++digits > 40)
                return FAIL(p, OFFER_ERR_SYNTAX);
            p->at++;
        }
        return digits > 0 ? 1 : FAIL(p, OFFER_ERR_SYNTAX);
    }
    return FAIL(p, OFFER_ERR_SYNTAX);
}

/* The rules for an address of a file: HTTPS, at most 512 printable characters, no user name or
 * fragment, and a host name that is not an IP address, not localhost and not a bracket form. */
static int url_ok(const char *url)
{
    const char *host, *authority_end, *stop;
    size_t length = strlen(url), i;
    int only_numbers = 1;

    if (length == 0 || length > OFFER_MAX_URL || strncmp(url, "https://", 8) != 0)
        return 0;
    for (i = 0; i < length; i++)
        if ((unsigned char)url[i] < 0x21 || (unsigned char)url[i] > 0x7e || url[i] == '#')
            return 0;
    host = url + 8;
    /* The authority ends at the first slash or question mark. A user name is an at sign in it. */
    for (authority_end = host; *authority_end && *authority_end != '/' && *authority_end != '?'; authority_end++)
        if (*authority_end == '@' || *authority_end == '[')
            return 0;
    for (stop = host; stop < authority_end && *stop != ':'; stop++)
        if (!((*stop >= '0' && *stop <= '9') || *stop == '.'))
            only_numbers = 0;
    if (stop == host || only_numbers)
        return 0;
    if ((size_t)(stop - host) == 9 && _strnicmp(host, "localhost", 9) == 0)
        return 0;
    if ((size_t)(stop - host) > 10 && _strnicmp(stop - 10, ".localhost", 10) == 0)
        return 0;
    return 1;
}

static int hash_ok(const char *hash)
{
    int i;

    if (strlen(hash) != 64)
        return 0;
    for (i = 0; i < 64; i++)
        if (!((hash[i] >= '0' && hash[i] <= '9') || (hash[i] >= 'a' && hash[i] <= 'f')))
            return 0;
    return 1;
}

static int parse_urls(Parser *p, OfferFile *file)
{
    int first = 1;

    if (!expect(p, '['))
        return 0;
    for (;;) {
        char text[OFFER_MAX_URL + 1];
        size_t length;

        if (peek(p, ']')) {
            p->at++;
            break;
        }
        if (!first && !expect(p, ','))
            return 0;
        first = 0;
        if (file->url_count >= OFFER_MAX_URLS)
            return FAIL(p, OFFER_ERR_LIMIT);
        if (!parse_string(p, text, sizeof text))
            return p->error == OFFER_ERR_FIELD ? (p->error = OFFER_ERR_URL, 0) : 0;
        if (!url_ok(text))
            return FAIL(p, OFFER_ERR_URL);
        length = strlen(text);
        file->urls[file->url_count] = malloc(length + 1);
        if (file->urls[file->url_count] == NULL)
            return FAIL(p, OFFER_ERR_MEMORY);
        memcpy(file->urls[file->url_count], text, length + 1);
        file->url_count++;
    }
    return 1;
}

enum { HAVE_PATH = 1, HAVE_HASH = 2, HAVE_SIZE = 4, HAVE_URLS = 8 };

static int parse_file(Parser *p, OfferFile *file, const OfferLimits *limits)
{
    unsigned have = 0;
    int first = 1;

    if (!expect(p, '{'))
        return 0;
    for (;;) {
        char key[64];

        if (peek(p, '}')) {
            p->at++;
            break;
        }
        if (!first && !expect(p, ','))
            return 0;
        first = 0;
        if (!parse_string(p, key, sizeof key) || !expect(p, ':'))
            return FAIL(p, OFFER_ERR_SYNTAX);
        if (strcmp(key, "path") == 0 && !(have & HAVE_PATH)) {
            have |= HAVE_PATH;
            if (!parse_string(p, file->path, sizeof file->path))
                return p->error == OFFER_ERR_FIELD ? (p->error = OFFER_ERR_PATH, 0) : 0;
        } else if (strcmp(key, "sha256") == 0 && !(have & HAVE_HASH)) {
            have |= HAVE_HASH;
            if (!parse_string(p, file->sha256, sizeof file->sha256))
                return p->error == OFFER_ERR_FIELD ? (p->error = OFFER_ERR_HASH, 0) : 0;
        } else if (strcmp(key, "size") == 0 && !(have & HAVE_SIZE)) {
            uint64_t size;

            have |= HAVE_SIZE;
            if (!parse_uint(p, &size, limits->file))
                return 0;
            file->size = (uint32_t)size;
        } else if (strcmp(key, "urls") == 0 && !(have & HAVE_URLS)) {
            have |= HAVE_URLS;
            if (!parse_urls(p, file))
                return 0;
        } else if (strcmp(key, "path") == 0 || strcmp(key, "sha256") == 0 || strcmp(key, "size") == 0 ||
                   strcmp(key, "urls") == 0) {
            return FAIL(p, OFFER_ERR_FIELD);
        } else if (!skip_value(p)) {
            return 0;
        }
    }
    if ((have & (HAVE_PATH | HAVE_HASH | HAVE_SIZE)) != (HAVE_PATH | HAVE_HASH | HAVE_SIZE))
        return FAIL(p, OFFER_ERR_FIELD);
    if (!asset_path_is_slot(file->path))
        return FAIL(p, OFFER_ERR_PATH);
    if (!hash_ok(file->sha256))
        return FAIL(p, OFFER_ERR_HASH);
    return 1;
}

static int path_compare(const void *a, const void *b)
{
    return strcmp((*(const OfferFile *const *)a)->path, (*(const OfferFile *const *)b)->path);
}

static int parse_files(Parser *p, OfferMod *mod, const OfferLimits *limits)
{
    int first = 1, capacity = 0, i;
    uint64_t sum = 0;
    const OfferFile **sorted;

    if (!expect(p, '['))
        return 0;
    for (;;) {
        OfferFile *file;

        if (peek(p, ']')) {
            p->at++;
            break;
        }
        if (!first && !expect(p, ','))
            return 0;
        first = 0;
        if (mod->file_count >= OFFER_MAX_FILES)
            return FAIL(p, OFFER_ERR_LIMIT);
        if (mod->file_count >= capacity) {
            OfferFile *grown;
            int more = capacity == 0 ? 16 : capacity * 2;

            if (more > OFFER_MAX_FILES)
                more = OFFER_MAX_FILES;
            grown = realloc(mod->files, (size_t)more * sizeof *grown);
            if (grown == NULL)
                return FAIL(p, OFFER_ERR_MEMORY);
            mod->files = grown;
            capacity = more;
        }
        file = &mod->files[mod->file_count];
        memset(file, 0, sizeof *file);
        mod->file_count++;
        if (!parse_file(p, file, limits))
            return 0;
        sum += file->size;
        if (sum > limits->mod)
            return FAIL(p, OFFER_ERR_LIMIT);
    }
    /* No path twice in a mod, and a world file needs a required mod that changes the simulation. */
    sorted = malloc((size_t)(mod->file_count > 0 ? mod->file_count : 1) * sizeof *sorted);
    if (sorted == NULL)
        return FAIL(p, OFFER_ERR_MEMORY);
    for (i = 0; i < mod->file_count; i++)
        sorted[i] = &mod->files[i];
    qsort(sorted, (size_t)mod->file_count, sizeof *sorted, path_compare);
    for (i = 1; i < mod->file_count; i++)
        if (strcmp(sorted[i - 1]->path, sorted[i]->path) == 0) {
            free(sorted);
            return FAIL(p, OFFER_ERR_DUPLICATE);
        }
    free(sorted);
    return 1;
}

enum { HAVE_ID = 1, HAVE_NAME = 2, HAVE_VERSION = 4, HAVE_REQUIRED = 8, HAVE_SIM = 16, HAVE_FILES = 32 };

static int parse_mod(Parser *p, OfferMod *mod, const OfferLimits *limits)
{
    unsigned have = 0;
    int first = 1, i;

    if (!expect(p, '{'))
        return 0;
    for (;;) {
        char key[64];

        if (peek(p, '}')) {
            p->at++;
            break;
        }
        if (!first && !expect(p, ','))
            return 0;
        first = 0;
        if (!parse_string(p, key, sizeof key) || !expect(p, ':'))
            return FAIL(p, OFFER_ERR_SYNTAX);
        if (strcmp(key, "id") == 0 && !(have & HAVE_ID)) {
            have |= HAVE_ID;
            if (!parse_string(p, mod->id, sizeof mod->id))
                return 0;
        } else if (strcmp(key, "name") == 0 && !(have & HAVE_NAME)) {
            have |= HAVE_NAME;
            if (!parse_string(p, mod->name, sizeof mod->name))
                return 0;
        } else if (strcmp(key, "version") == 0 && !(have & HAVE_VERSION)) {
            have |= HAVE_VERSION;
            if (!parse_string(p, mod->version, sizeof mod->version))
                return 0;
        } else if (strcmp(key, "required") == 0 && !(have & HAVE_REQUIRED)) {
            have |= HAVE_REQUIRED;
            if (!parse_bool(p, &mod->required))
                return 0;
        } else if (strcmp(key, "sim") == 0 && !(have & HAVE_SIM)) {
            have |= HAVE_SIM;
            if (!parse_bool(p, &mod->sim))
                return 0;
        } else if (strcmp(key, "files") == 0 && !(have & HAVE_FILES)) {
            have |= HAVE_FILES;
            if (!parse_files(p, mod, limits))
                return 0;
        } else if (strcmp(key, "id") == 0 || strcmp(key, "name") == 0 || strcmp(key, "version") == 0 ||
                   strcmp(key, "required") == 0 || strcmp(key, "sim") == 0 || strcmp(key, "files") == 0) {
            return FAIL(p, OFFER_ERR_FIELD);
        } else if (!skip_value(p)) {
            return 0;
        }
    }
    if ((have & (HAVE_ID | HAVE_NAME | HAVE_VERSION | HAVE_REQUIRED | HAVE_SIM | HAVE_FILES)) !=
        (HAVE_ID | HAVE_NAME | HAVE_VERSION | HAVE_REQUIRED | HAVE_SIM | HAVE_FILES))
        return FAIL(p, OFFER_ERR_FIELD);
    if (!sr_name_ok(mod->id) || mod->name[0] == 0)
        return FAIL(p, OFFER_ERR_FIELD);
    for (i = 0; i < mod->file_count; i++)
        if (asset_path_is_world_slot(mod->files[i].path) && !(mod->required && mod->sim))
            return FAIL(p, OFFER_ERR_WORLD);
    return 1;
}

static int parse_mods(Parser *p, Offer *offer, const OfferLimits *limits)
{
    int first = 1, i;
    uint64_t total = 0;

    if (!expect(p, '['))
        return 0;
    for (;;) {
        OfferMod *mod;
        int k;

        if (peek(p, ']')) {
            p->at++;
            break;
        }
        if (!first && !expect(p, ','))
            return 0;
        first = 0;
        if (offer->mod_count >= OFFER_MAX_MODS)
            return FAIL(p, OFFER_ERR_LIMIT);
        mod = &offer->mods[offer->mod_count++];
        memset(mod, 0, sizeof *mod);
        if (!parse_mod(p, mod, limits))
            return 0;
        for (k = 0; k < offer->mod_count - 1; k++)
            if (strcmp(offer->mods[k].id, mod->id) == 0)
                return FAIL(p, OFFER_ERR_DUPLICATE);
        for (i = 0; i < mod->file_count; i++)
            total += mod->files[i].size;
        if (total > limits->total)
            return FAIL(p, OFFER_ERR_LIMIT);
    }
    return 1;
}

/* The plugins are information only: keep the id, the name and the version of at most 32. */
static int parse_plugins(Parser *p, Offer *offer)
{
    int first = 1;

    if (!expect(p, '['))
        return 0;
    for (;;) {
        OfferPlugin *plugin;
        int object_first = 1;

        if (peek(p, ']')) {
            p->at++;
            break;
        }
        if (!first && !expect(p, ','))
            return 0;
        first = 0;
        if (offer->plugin_count >= OFFER_MAX_PLUGINS)
            return FAIL(p, OFFER_ERR_LIMIT);
        plugin = &offer->plugins[offer->plugin_count++];
        memset(plugin, 0, sizeof *plugin);
        if (!expect(p, '{'))
            return 0;
        for (;;) {
            char key[64];

            if (peek(p, '}')) {
                p->at++;
                break;
            }
            if (!object_first && !expect(p, ','))
                return 0;
            object_first = 0;
            if (!parse_string(p, key, sizeof key) || !expect(p, ':'))
                return FAIL(p, OFFER_ERR_SYNTAX);
            if (strcmp(key, "id") == 0) {
                if (!parse_string(p, plugin->id, sizeof plugin->id))
                    return 0;
            } else if (strcmp(key, "name") == 0) {
                if (!parse_string(p, plugin->name, sizeof plugin->name))
                    return 0;
            } else if (strcmp(key, "version") == 0) {
                if (!parse_string(p, plugin->version, sizeof plugin->version))
                    return 0;
            } else if (!skip_value(p)) {
                return 0;
            }
        }
    }
    return 1;
}

enum { HAVE_API = 1, HAVE_STATUS = 2, HAVE_MODS = 4, HAVE_REASON = 8, HAVE_PLUGINS = 16 };

static OfferError parse_offer(Parser *p, const OfferLimits *limits, Offer *offer)
{
    unsigned have = 0;
    int first = 1;
    char status[16] = "";

    if (!expect(p, '{'))
        return p->error;
    for (;;) {
        char key[64];

        if (peek(p, '}')) {
            p->at++;
            break;
        }
        if (!first && !expect(p, ','))
            return p->error;
        first = 0;
        if (!parse_string(p, key, sizeof key) || !expect(p, ':'))
            return p->error ? p->error : OFFER_ERR_SYNTAX;
        if (strcmp(key, "api") == 0 && !(have & HAVE_API)) {
            uint64_t api;

            have |= HAVE_API;
            if (!parse_uint(p, &api, 1000))
                return p->error;
            offer->api = (int)api;
        } else if (strcmp(key, "status") == 0 && !(have & HAVE_STATUS)) {
            have |= HAVE_STATUS;
            if (!parse_string(p, status, sizeof status))
                return p->error;
        } else if (strcmp(key, "reason") == 0 && !(have & HAVE_REASON)) {
            have |= HAVE_REASON;
            if (!parse_string(p, offer->reason, sizeof offer->reason))
                return p->error;
        } else if (strcmp(key, "mods") == 0 && !(have & HAVE_MODS)) {
            have |= HAVE_MODS;
            if (!parse_mods(p, offer, limits))
                return p->error;
        } else if (strcmp(key, "plugins") == 0 && !(have & HAVE_PLUGINS)) {
            have |= HAVE_PLUGINS;
            if (!parse_plugins(p, offer))
                return p->error;
        } else if (strcmp(key, "api") == 0 || strcmp(key, "status") == 0 || strcmp(key, "reason") == 0 ||
                   strcmp(key, "mods") == 0 || strcmp(key, "plugins") == 0) {
            return OFFER_ERR_FIELD;
        } else if (!skip_value(p)) {
            return p->error;
        }
    }
    skip_space(p);
    if (p->at != p->end)
        return OFFER_ERR_SYNTAX;
    if (!(have & HAVE_API) || !(have & HAVE_STATUS))
        return OFFER_ERR_FIELD;
    if (offer->api < 1 || offer->api > limits->api)
        return OFFER_ERR_API;
    if (strcmp(status, "ok") == 0)
        offer->status = OFFER_STATUS_OK;
    else if (strcmp(status, "incompatible") == 0)
        offer->status = OFFER_STATUS_INCOMPATIBLE;
    else if (strcmp(status, "none") == 0)
        offer->status = OFFER_STATUS_NONE;
    else
        return OFFER_ERR_STATUS;
    if (offer->status == OFFER_STATUS_OK && offer->mod_count == 0)
        return OFFER_ERR_STATUS;
    if (offer->status != OFFER_STATUS_OK && offer->mod_count != 0)
        return OFFER_ERR_STATUS;
    if (offer->status == OFFER_STATUS_INCOMPATIBLE && offer->reason[0] == 0)
        return OFFER_ERR_STATUS;
    return OFFER_ERR_NONE;
}

void offer_free(Offer *offer)
{
    int m, f, u;

    if (offer == NULL)
        return;
    for (m = 0; m < offer->mod_count; m++) {
        for (f = 0; f < offer->mods[m].file_count; f++)
            for (u = 0; u < offer->mods[m].files[f].url_count; u++)
                free(offer->mods[m].files[f].urls[u]);
        free(offer->mods[m].files);
    }
    memset(offer, 0, sizeof *offer);
}

OfferError offer_parse(const char *json, size_t length, const OfferLimits *limits, Offer *out)
{
    Parser parser;
    OfferError error;

    if (out == NULL || limits == NULL)
        return OFFER_ERR_FIELD;
    memset(out, 0, sizeof *out);
    if (json == NULL || length == 0 || length > OFFER_MAX_BYTES)
        return OFFER_ERR_SIZE;
    parser.at = json;
    parser.end = json + length;
    parser.depth = 0;
    parser.error = OFFER_ERR_NONE;
    error = parse_offer(&parser, limits, out);
    if (error == OFFER_ERR_NONE && parser.error != OFFER_ERR_NONE)
        error = parser.error;
    if (error != OFFER_ERR_NONE)
        offer_free(out);
    return error;
}

const char *offer_error_text(OfferError error)
{
    static const char *const texts[OFFER_ERR_COUNT] = {
        "no error", "the offer has a bad length", "the offer is not valid JSON", "the offer nests too deep",
        "a field is missing, repeated, wrong or too long", "a version that the client does not know",
        "a status that does not fit the offer", "a limit is passed", "a path names no slot",
        "a hash is not 64 lower case hex digits", "an address breaks the rules", "a path or an id twice",
        "a world file in a mod that is not required and sim", "out of memory"};

    return error >= 0 && error < OFFER_ERR_COUNT ? texts[error] : "unknown error";
}
