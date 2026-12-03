/* The system side of the host module on Windows: the disk, the secure random bytes and the HTTP service of the
 * offer and the files. The service program (host_service.c) and the game server both use it. */
#ifndef OVERROSA_HOST_NET_H
#define OVERROSA_HOST_NET_H

#include <stdint.h>
#include <stddef.h>

#include <winsock2.h>

#include "host.h"

/* The disk for HostConfig.fs. A link never reaches the module. */
extern const HostFs host_net_fs;

/* The secure random source for HostConfig.random. It stops the program when the system has none. */
void host_net_random(void *user, uint8_t *out, size_t count);

/* The address of a datagram or a connection as the module wants it. */
void host_net_address(const struct sockaddr_in *from, HostAddress *address);

/* Two functions that make a call of the module exclusive. The server calls the module from its own thread (the
 * packets) and from the HTTP thread. Both can be NULL when only one thread calls it. */
typedef struct HostNetLock {
    void (*lock)(void *user);
    void (*unlock)(void *user);
    void *user;
} HostNetLock;

/* Accept one connection on the listening socket, read the request with time limits, call host_http, send the
 * answer and close. "log" is 1 to write one line for each request on the standard output. */
void host_net_serve(Host *host, SOCKET listener, const HostNetLock *lock, int log);

#endif /* OVERROSA_HOST_NET_H */
