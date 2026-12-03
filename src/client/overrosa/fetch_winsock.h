/* The sockets of Windows for the HTTP client (fetch.h). The address is a number (an IPv4 or an IPv6
 * address as text): the code makes no name lookup. */
#ifndef SR_FETCH_WINSOCK_H
#define SR_FETCH_WINSOCK_H

#include "fetch.h"

/* The I/O that uses Winsock. It starts Winsock the first time. Return NULL when Winsock does not start. */
const FetchIo *fetch_winsock_io(void);

#endif /* SR_FETCH_WINSOCK_H */
