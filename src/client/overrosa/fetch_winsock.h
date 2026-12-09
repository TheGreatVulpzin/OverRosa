/* The sockets of Windows for the HTTP client (fetch.h). The address is a number (an IPv4 or an IPv6
 * address as text): the code makes no name lookup. */
#ifndef SR_FETCH_WINSOCK_H
#define SR_FETCH_WINSOCK_H

#include "fetch.h"

/* The I/O that uses Winsock. It starts Winsock the first time. Return NULL when Winsock does not start. */
const FetchIo *fetch_winsock_io(void);

/* A runner for JoinHooks.run_workers: it starts "count" threads that call fn(argument, index), and waits for them. */
int fetch_winsock_run_workers(void *context, int count, void (*fn)(void *argument, int index), void *argument);

#endif /* SR_FETCH_WINSOCK_H */
