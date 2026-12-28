/* The menu of a shop of a mod. See shop.h.
 *
 * The rows and the prices come from the records file (shops_catalog), so the player changes the tab and the page with no packet. The server sends only
 * the rows that changed (WireShop). A button of a row sends the shop and the row, and the server checks both. */
#include "menu/shop.h"

#include <stdio.h>
#include <string.h>

#include "client.h"
#include "menu/items.h"
#include "shops.h"
#include "sr_runtime.h"

#define PAGE_ROWS 10 /* the rows with a key: 1 to 9 and 0 */
#define LEFT 4.0f
#define TOP 128.0f
#define WIDTH 252.0f
#define HEIGHT 32.0f
#define HALF_WIDTH 124.0f
#define FONT 16.0f
#define SMALL_FONT 14.0f
#define TITLE_FONT 20.0f
#define NO_TAB (-1)

/* SDL scancodes. */
#define KEY_1 30
#define KEY_PAGE_UP 0x4b
#define KEY_PAGE_DOWN 0x4e
#define KEY_BACK 0x35

enum { OPTION_KEY = 1, OPTION_CHOICE = 11, OPTION_DISABLED = 20 };
enum { ALIGN_LEFT = 0, ALIGN_RIGHT = 2 };

static WireShop parts[WIRE_SHOP_PARTS]; /* a part with the shop 0 holds nothing */
static int open_shop, open_tab = NO_TAB, open_page;
static ShopMenuStats stats;

void shop_menu_set(const WireShop *shop)
{
    parts[shop->part] = *shop;
}

void shop_menu_clear(void)
{
    memset(parts, 0, sizeof parts);
}

const ShopMenuStats *shop_menu_stats(void)
{
    return &stats;
}

/* What the row is now: the values of the record, or the ones of the server. */
static WireShopRow row_now(int number, const Shop *shop, int row)
{
    const WireShop *part = &parts[row / WIRE_SHOP_PART_ROWS];
    const ShopRow *r = &shop->rows[row];
    WireShopRow now = {0, 0, (uint16_t)(r->stock > 0 ? r->stock : WIRE_SHOP_NO_STOCK), r->price};
    int i;

    for (i = 0; part->shop == number && i < part->count; i++)
        if (part->rows[i].place == row % WIRE_SHOP_PART_ROWS)
            now = part->rows[i];
    if (r->number == SHOP_NOTHING)
        now.flags |= WIRE_SHOP_HIDDEN;
    return now;
}

static const char *row_name(const ShopRow *row)
{
    const ShopAction *action;

    switch (row->kind) {
    case MOD_TARGET_ITEM: return sr_data_itemtype[row->number].name;
    case MOD_TARGET_ACTION:
        action = shop_catalog_action(shops_catalog(), row->number);
        return action != NULL ? action->title : "";
    default: return sr_data_objecttype[row->number].name;
    }
}

static void button(const char *text, float x, float y, float width, int *value, int number, int key)
{
    createmenubutton(text, x, y, width, HEIGHT, FONT, 0, 1.0f, 1.0f, 1.0f, 1.0f);
    setmenuitem(OPTION_CHOICE, value, number);
    if (key != 0)
        setmenuitem(OPTION_KEY, key);
}

static void small_text(const char *text, float x, float y, int align)
{
    setmenuiteminfo(text, x, y, SMALL_FONT, (uint32_t)align, 1.0f, 1.0f, 1.0f, 1.0f);
}

/* One row. The price is at the left corner. The right corner says what is left, or why the player cannot have it. */
static void row_button(const Player *player, int *action, const Shop *shop, int number, int row, int line)
{
    const ShopRow *r = &shop->rows[row];
    const WireShopRow now = row_now(number, shop, row);
    const float y = TOP + (float)line * HEIGHT;
    const int sells = row >= shop->sell_first;
    char text[64];
    int off = (now.flags & (WIRE_SHOP_BLOCKED | WIRE_SHOP_LIMIT)) != 0;

    button(row_name(r), LEFT, y, WIDTH, action, SHOP_ACTION(number, row), KEY_1 + line);
    snprintf(text, sizeof text, sells ? "+$%d" : "$%d", (int)now.price);
    small_text(text, LEFT + 2.0f, y + 2.0f, ALIGN_LEFT);
    text[0] = 0;
    if ((now.flags & WIRE_SHOP_LIMIT) != 0)
        snprintf(text, sizeof text, "Limit Reached");
    else if (now.stock == 0)
        snprintf(text, sizeof text, "Sold Out");
    else if (now.stock != WIRE_SHOP_NO_STOCK)
        snprintf(text, sizeof text, "%d left", now.stock);
    if (text[0] != 0)
        small_text(text, LEFT + WIDTH - 2.0f, y + 2.0f, ALIGN_RIGHT);
    if (sells)
        off |= (unsigned)player->human_id >= SR_HUMAN_CAPACITY || shops_carried_item(&sr_humans[player->human_id], r->number) == -1;
    else
        off |= now.stock == 0 || player->money < now.price;
    if (off)
        setmenuitem(OPTION_DISABLED);
}

/* The title goes with the last button, because a text needs an item. */
static void title(const char *text)
{
    setmenuiteminfo(text, LEFT, TOP - 28.0f, TITLE_FONT, ALIGN_LEFT, 1.0f, 1.0f, 1.0f, 1.0f);
}

static void done_button(float y)
{
    button("Done", LEFT, y, WIDTH, &cl_data_input_cursor, 0, 0);
}

/* The rows of a tab, or of the sale, that the player can see. */
static void build_rows(const Player *player, int *action, const Shop *shop, int number, int first, int count, const char *name, int has_back)
{
    char text[32];
    float y;
    int seen = 0, row, pages;

    for (row = first; row < first + count; row++)
        seen += (row_now(number, shop, row).flags & WIRE_SHOP_HIDDEN) == 0;
    pages = seen > 0 ? (seen + PAGE_ROWS - 1) / PAGE_ROWS : 1;
    if (open_page >= pages)
        open_page = pages - 1;
    if (open_page < 0)
        open_page = 0;
    stats.page = open_page;
    stats.pages = pages;
    for (row = first, seen = 0; row < first + count; row++) {
        if ((row_now(number, shop, row).flags & WIRE_SHOP_HIDDEN) != 0)
            continue;
        if (seen / PAGE_ROWS == open_page)
            row_button(player, action, shop, number, row, seen % PAGE_ROWS);
        seen++;
    }
    stats.rows = seen;
    /* With more than one page the buttons under the rows do not move. */
    y = TOP + (float)(pages > 1 ? PAGE_ROWS : seen) * HEIGHT + HEIGHT * 0.5f;
    if (pages > 1) {
        button("Page Up", LEFT, y, HALF_WIDTH, &open_page, open_page - 1, KEY_PAGE_UP);
        if (open_page == 0)
            setmenuitem(OPTION_DISABLED);
        button("Page Down", LEFT + WIDTH - HALF_WIDTH, y, HALF_WIDTH, &open_page, open_page + 1, KEY_PAGE_DOWN);
        if (open_page == pages - 1)
            setmenuitem(OPTION_DISABLED);
        y += HEIGHT * 1.5f;
    }
    if (has_back)
        button("Back", LEFT, y, WIDTH, &open_tab, NO_TAB, KEY_BACK);
    else
        done_button(y);
    title(name);
    if (pages > 1) {
        snprintf(text, sizeof text, "Page %d/%d", open_page + 1, pages);
        small_text(text, LEFT + WIDTH - 2.0f, TOP - 22.0f, ALIGN_RIGHT);
    }
}

void shop_menu_build(int index)
{
    Player *player = &sr_data_player[index];
    const int number = player->menu_building;
    const Shop *shop = shop_catalog_entry(shops_catalog(), number);
    int choices, only, i;

    memset(&stats, 0, sizeof stats);
    if (shop == NULL) {
        done_button(TOP);
        return;
    }
    /* A menu that opens starts at its first screen. */
    if (number != open_shop || cl_data_input_cursor_previous == 0) {
        open_shop = number;
        open_tab = NO_TAB;
        open_page = 0;
    }
    choices = shop->tab_count + (shop->sell_first < shop->row_count);
    only = choices == 1;
    if (open_tab == NO_TAB && !only) {
        open_page = 0;
        for (i = 0; i < choices; i++)
            button(i < shop->tab_count ? shop->tabs[i].title : "Sell", LEFT, TOP + (float)i * HEIGHT, WIDTH, &open_tab, i, i < PAGE_ROWS ? KEY_1 + i : 0);
        done_button(TOP + ((float)choices + 0.5f) * HEIGHT);
        title(shop->title);
        return;
    }
    i = only ? 0 : open_tab;
    if (i < shop->tab_count)
        build_rows(player, &player->menu_action, shop, number, shop->tabs[i].first, shop->tabs[i].count, only ? shop->title : shop->tabs[i].title, !only);
    else
        build_rows(player, &player->menu_action, shop, number, shop->sell_first, shop->row_count - shop->sell_first, only ? shop->title : "Sell", !only);
}
