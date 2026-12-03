/* The host module inside the game server: the server gives the module each datagram before the game reads it, and
 * a thread serves the offer and the files over HTTP on the game port. See docs/server-host.md. */
#ifndef SR_OVERROSA_SERVER_H
#define SR_OVERROSA_SERVER_H

#include <stdint.h>

/* Start the host when the folder overrosa/mods exists next to the server. The game socket is open and its port is
 * known. Return 1 when the host runs, and 0 when there is no folder or the host cannot start (the server then runs
 * as before, with no OverRosa). */
int overrosa_server_start(uint16_t port);

/* Stop the thread and free the host. It is safe to call when the host does not run. */
void overrosa_server_stop(void);

#endif /* SR_OVERROSA_SERVER_H */
