/* The pages of the lists on the screen. A list that does not fit has pages, and the same two keys turn the page of every list.
 *
 * A list tells the number of its pages each time that it is on the screen, and gets the page to show. With more than one list open the keys turn the
 * one that opened last. A list that closes starts at its first page the next time. */
#ifndef SR_CLIENT_PAGES_H
#define SR_CLIENT_PAGES_H

#include <stddef.h>

typedef enum PageList { PAGES_INFO, PAGES_STATUSES, PAGES_PHONES, PAGES_PLAYERS, PAGES_SHOP_TABS, PAGES_SHOP, PAGE_LISTS } PageList;

/* The pages that a number of lines needs. It is at least 1. */
int pages_for(int lines, int lines_of_page);

/* The list is on the screen with this number of pages. Return the page to show, from 0. */
int pages_show(PageList list, int count);
/* The page as a value that a menu item can change. */
int *pages_place(PageList list);
/* Write "Page 1/2". Return 0 for a list with one page: it shows no text. */
int pages_text(PageList list, char *out, size_t size);

/* Say if a list with more than one page is on the screen. */
int pages_open(void);
/* Read the two keys. */
void pages_read_keys(void);
/* Say if a page key went down now and turns a page, so another use of the same key must wait. */
int pages_use_key(void);

#endif /* SR_CLIENT_PAGES_H */
