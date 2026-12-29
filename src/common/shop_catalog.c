/* The catalog of the shops of the active mods. See shop_catalog.h. */
#include "shop_catalog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "action_records.h"

typedef struct ShopEntry {
    char mod[MOD_NAME_SIZE];
    ShopRecord record;
} ShopEntry;

typedef struct ActionEntry {
    char mod[MOD_NAME_SIZE];
    ActionRecord record;
} ActionEntry;

typedef struct Build {
    const ShopSource *source;
    ModTable actions;
    ShopCatalog *catalog;
    const ShopEntry *entry; /* the shop that the build makes now */
    Shop *shop;
    int room; /* of the rows of the shop */
    int failed;
} Build;

static int table_read(ModTable *table, const ModType *type, size_t entry_size, char issues[][MOD_TABLE_ISSUE_SIZE], const char *text, size_t length)
{
    table->type = type;
    table->grows = 1;
    table->entry_size = entry_size;
    table->record_at = MOD_NAME_SIZE;
    table->issues = issues;
    return mod_table_read(table, text, length);
}

/* ---- one row ---- */

/* The value of a thing in the record of the shop, or -1. A name with a mod id counts first, then a name of the mod of the shop, and then the same
 * name in any mod: a patch writes price.<name> for a thing of its own mod. */
static int value_of(const Build *b, ShopValueKind kind, const char *mod, const char *name)
{
    const ShopRecord *r = &b->entry->record;
    int i, best = 0, value = -1;

    for (i = 0; i < r->values.count; i++) {
        const ShopValue *v = &r->values.list[i];
        const char *ref = shop_value_name(r, v);
        char other[MOD_NAME_SIZE], thing[MOD_NAME_SIZE];
        int rank;

        if (v->kind != (int)kind || !mod_ref_split(ref, b->entry->mod, other, thing, sizeof other) || !mod_name_equal(thing, name))
            continue;
        rank = strchr(ref, ':') != NULL ? (mod_name_equal(other, mod) ? 3 : 0) : mod_name_equal(other, mod) ? 2 : 1;
        if (rank > best) {
            best = rank;
            value = v->value;
        }
    }
    return value;
}

static ShopRow *new_row(Build *b)
{
    Shop *shop = b->shop;

    if (shop->row_count == SHOP_ROWS_MAX)
        return NULL;
    if (shop->row_count == b->room) {
        const int room = b->room > 0 ? b->room * 2 : 16;
        ShopRow *rows = realloc(shop->rows, (size_t)room * sizeof *rows);

        if (rows == NULL) {
            b->failed = 1;
            return NULL;
        }
        shop->rows = rows;
        b->room = room;
    }
    memset(&shop->rows[shop->row_count], 0, sizeof *shop->rows);
    return &shop->rows[shop->row_count++];
}

static int own_price(const Build *b, ModTarget kind, int number)
{
    const ShopAction *action = kind == MOD_TARGET_ACTION ? shop_catalog_action(b->catalog, number) : NULL;
    const int price = action != NULL ? action->price : kind != MOD_TARGET_ACTION ? b->source->price(kind, number) : 0;

    return price > 0 ? price : 0;
}

static void add_row(Build *b, ModTarget kind, int number, const char *mod, const char *name, int sell)
{
    const Shop *shop = b->shop;
    ShopRow *row = new_row(b);
    double price;
    int value, i;

    if (row == NULL)
        return;
    row->kind = kind;
    row->number = number;
    row->same = shop->row_count - 1;
    if (number == SHOP_NOTHING)
        return;
    value = value_of(b, SHOP_VALUE_PRICE, mod, name);
    price = (value >= 0 ? value : own_price(b, kind, number)) * (double)b->entry->record.price_scale;
    if (sell) {
        value = value_of(b, SHOP_VALUE_SELL_PRICE, mod, name);
        price = value >= 0 ? value : price * 0.5;
        row->price = (int)price;
        return;
    }
    row->price = (int)(price + 0.5);
    value = value_of(b, SHOP_VALUE_STOCK, mod, name);
    row->stock = value > 0 ? value : 0;
    for (i = 0; i < shop->row_count - 1; i++)
        if (shop->rows[i].kind == kind && shop->rows[i].number == number) {
            row->same = i;
            break;
        }
}

/* The number of a name of a list. "kind" gets the kind of the thing. */
static int find_thing(const Build *b, const char *mod, const char *name, int sell, ModTarget *kind)
{
    int i, number;

    for (i = 0; (*kind = mod_target_kind(MOD_TARGET_PRODUCT, i)) != MOD_TARGET_NONE && (!sell || i == 0); i++) {
        if (*kind == MOD_TARGET_ACTION) {
            number = mod_table_number(&b->actions, mod, name);
            /* An action with no title has no text for its button. A client does not have it at all. */
            if (number >= 0 && shop_catalog_action(b->catalog, number)->title[0] == 0)
                number = SHOP_NOTHING;
        } else {
            number = b->source->find(*kind, mod, name);
        }
        if (number >= 0)
            return number;
    }
    *kind = MOD_TARGET_ITEM;
    return SHOP_NOTHING;
}

static void add_list(Build *b, const char *list, int sell)
{
    char ref[MOD_REF_SIZE], mod[MOD_NAME_SIZE], name[MOD_NAME_SIZE];

    while (mod_list_next(&list, ref, sizeof ref)) {
        ModTarget kind;
        int number;

        if (!mod_ref_split(ref, b->entry->mod, mod, name, sizeof mod))
            continue;
        number = find_thing(b, mod, name, sell, &kind);
        add_row(b, kind, number, mod, name, sell);
    }
}

/* The things that name this shop in their key "shop". A thing that has a row already gets no second one. */
static void add_short_form(Build *b)
{
    const char *mod = b->entry->mod, *name = b->entry->record.name;
    ShopThing thing;
    int at = 0;

    while (b->source->next(&at, &thing)) {
        const char *list = thing.sale->shop;
        char ref[MOD_REF_SIZE], other[MOD_NAME_SIZE], shop[MOD_NAME_SIZE];
        int i, here = 0;

        while (!here && mod_list_next(&list, ref, sizeof ref))
            here = mod_ref_split(ref, thing.mod, other, shop, sizeof other) && mod_name_equal(other, mod) && mod_name_equal(shop, name);
        for (i = 0; here && i < b->shop->row_count; i++)
            here = b->shop->rows[i].kind != thing.kind || b->shop->rows[i].number != thing.number;
        if (here)
            add_row(b, thing.kind, thing.number, thing.mod, thing.name, 0);
    }
}

/* ---- the shops ---- */

static void add_tab(Build *b, const char *title, int first)
{
    ShopPage *tab = &b->shop->tabs[b->shop->tab_count];

    if (b->shop->row_count == first)
        return;
    snprintf(tab->title, sizeof tab->title, "%s", title);
    tab->first = first;
    tab->count = b->shop->row_count - first;
    b->shop->tab_count++;
}

static void make_shop(Build *b)
{
    const ShopRecord *r = &b->entry->record;
    Shop *shop = b->shop;
    char title[MOD_TITLE_SIZE];
    int i, first;

    snprintf(shop->mod, sizeof shop->mod, "%s", b->entry->mod);
    snprintf(shop->name, sizeof shop->name, "%s", r->name);
    snprintf(shop->title, sizeof shop->title, "%s", r->title);
    shop->location = malloc(strlen(r->location) + 1);
    shop->delivery_spawn = malloc(strlen(r->delivery_spawn) + 1);
    if (shop->location == NULL || shop->delivery_spawn == NULL) {
        b->failed = 1;
        return;
    }
    strcpy(shop->location, r->location);
    strcpy(shop->delivery_spawn, r->delivery_spawn);
    strcpy(shop->condition, r->condition);
    shop->restock_time = r->restock_time;
    shop->buy_limit = r->buy_limit;
    shop->buy_limit_time = r->buy_limit_time;
    memcpy(shop->open_hours, r->open_hours, sizeof shop->open_hours);
    strcpy(shop->buy_action, r->buy_action);
    strcpy(shop->buy_effect, r->buy_effect);
    strcpy(shop->sell_action, r->sell_action);
    strcpy(shop->sell_effect, r->sell_effect);
    if (b->source == NULL)
        return;
    b->room = 0;
    add_list(b, r->buy_list, 0);
    add_short_form(b);
    add_tab(b, "Buy", 0);
    for (i = 0; i < r->tab_count; i++) {
        first = shop->row_count;
        shop_title(r->tabs[i].name, title, sizeof title);
        add_list(b, r->tabs[i].list, 0);
        add_tab(b, title, first);
    }
    shop->sell_first = shop->row_count;
    add_list(b, r->sell_list, 1);
}

static int read_actions(Build *b, const char *text, size_t length)
{
    static char issues[MOD_TABLE_ISSUES][MOD_TABLE_ISSUE_SIZE];
    ShopCatalog *catalog = b->catalog;
    int i;

    if (table_read(&b->actions, &mod_type_action, sizeof(ActionEntry), issues, text, length) == 0)
        return 1;
    catalog->actions = calloc((size_t)b->actions.count, sizeof *catalog->actions);
    if (catalog->actions == NULL)
        return 0;
    catalog->action_count = b->actions.count;
    for (i = 0; i < b->actions.count; i++) {
        const ActionEntry *entry = (const ActionEntry *)b->actions.entries + i;

        if (entry->mod[0] == 0)
            continue;
        strcpy(catalog->actions[i].title, entry->record.title);
        catalog->actions[i].price = entry->record.price;
    }
    return 1;
}

int shop_catalog_build(ShopCatalog *catalog, const char *text, size_t length, const ShopSource *source)
{
    Build b = {0};
    ModTable shops = {0};
    int i;

    shop_catalog_free(catalog);
    b.catalog = catalog;
    b.source = source;
    if (table_read(&shops, &mod_type_shop, sizeof(ShopEntry), catalog->issues, text, length) > 0) {
        catalog->shops = calloc((size_t)shops.count, sizeof *catalog->shops);
        b.failed = catalog->shops == NULL || !read_actions(&b, text, length);
        catalog->count = b.failed ? 0 : shops.count;
    }
    catalog->issue_count = shops.issue_count;
    for (i = 0; i < catalog->count && !b.failed; i++) {
        b.entry = (const ShopEntry *)shops.entries + i;
        b.shop = &catalog->shops[i];
        if (b.entry->mod[0] != 0)
            make_shop(&b);
    }
    free(shops.entries);
    free(b.actions.entries);
    if (b.failed)
        shop_catalog_free(catalog);
    return catalog->count;
}

void shop_catalog_free(ShopCatalog *catalog)
{
    int i;

    for (i = 0; i < catalog->count; i++) {
        free(catalog->shops[i].rows);
        free(catalog->shops[i].location);
        free(catalog->shops[i].delivery_spawn);
    }
    free(catalog->shops);
    free(catalog->actions);
    memset(catalog, 0, sizeof *catalog);
}

const Shop *shop_catalog_entry(const ShopCatalog *catalog, int number)
{
    const int place = mod_type_place(&mod_type_shop, number);

    return place >= 0 && place < catalog->count && catalog->shops[place].mod[0] != 0 ? &catalog->shops[place] : NULL;
}

int shop_catalog_find(const ShopCatalog *catalog, const char *mod, const char *name)
{
    int i;

    for (i = 0; i < catalog->count; i++)
        if (catalog->shops[i].mod[0] != 0 && mod_name_equal(catalog->shops[i].mod, mod) && mod_name_equal(catalog->shops[i].name, name))
            return mod_type_number(&mod_type_shop, i);
    return 0;
}

const ShopAction *shop_catalog_action(const ShopCatalog *catalog, int number)
{
    const int place = mod_type_place(&mod_type_action, number);

    return place >= 0 && place < catalog->action_count ? &catalog->actions[place] : NULL;
}

int shop_is_open(const Shop *shop, double hour)
{
    const int from = shop->open_hours[0], to = shop->open_hours[1];

    if (from == to)
        return 1;
    /* 22..6 goes over midnight. */
    return from < to ? hour >= from && hour < to : hour >= from || hour < to;
}
