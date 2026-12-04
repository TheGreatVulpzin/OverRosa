/* The join of the client to a server, seen from the OverRosa side: the answer to the ring, the offer,
 * the download of the files and the start of the session layer. The game keeps its own join (the
 * packets that repeat each 100 ms). This code only decides what the client does with a ring, when the
 * game may send its join, and what the client has when the game starts. It has no screen: the menu
 * (step 4 of M5) reads the state and calls the functions below. See docs/client-join.md and
 * docs/protocol.md.
 *
 * The calls that wait (join_flow_get_offer, join_flow_download) can take seconds. The caller runs them
 * in the way that suits it, and the progress function can stop them.
 */
#ifndef SR_JOIN_FLOW_H
#define SR_JOIN_FLOW_H

#include <stddef.h>
#include <stdint.h>

#include "fetch.h"
#include "offer.h"
#include "session_files.h"
#include "url_fetch.h"
#include "wire.h"

#define JOIN_ERROR_SIZE 160
#define JOIN_HOST_SIZE 64
#define JOIN_OFFER_RETRIES 5
/* A host with many players at once answers 503 ("busy") and the client waits and asks again. These are the most
 * tries after a 503 for one request, with JOIN_BUSY_WAIT_MS between them (about a minute in all). */
#define JOIN_BUSY_RETRIES 30
#define JOIN_BUSY_WAIT_MS 2000
/* The hosts that the client may use besides the default list (the ones of the player), and the most hosts that
 * one screen asks about. A host past the limit is not asked, so it is not used. */
#define JOIN_MAX_ALLOWED 72
#define JOIN_MAX_SOURCES 8

typedef enum JoinState {
    /* The client does not use OverRosa (the option is off): every ring is ignored. */
    JOIN_OFF,
    /* The game sends its join. No ring yet. */
    JOIN_WAITING,
    /* The ring came and the answer went out. The game must not send its join now. */
    JOIN_ANSWERED,
    /* The offer is in. The player chooses (the consent screen). The game must not send its join. */
    JOIN_CONSENT,
    /* The server has no file for this client. The game joins as usual. */
    JOIN_NONE,
    /* The server cannot take this client, or this client cannot take the server. The reason is in "error". */
    JOIN_INCOMPATIBLE,
    /* All the files are in the cache and the session layer is on. The game sends its join. */
    JOIN_READY,
    /* A reply of the game came with no ring: a server without OverRosa. The game joins as usual. */
    JOIN_VANILLA,
    /* Something failed (the text is in "error"). In JOIN_CONSENT a download that failed stays retryable. */
    JOIN_FAILED
} JoinState;

/* What the client can do, and the ways out of this code. */
typedef struct JoinHooks {
    void *context;
    /* Send a UDP packet to the server (the same address and port as the join). */
    void (*send_udp)(void *context, const void *data, size_t length);
    /* Wait. */
    void (*sleep_ms)(void *context, unsigned ms);
    const FetchIo *fetch_io;
    /* The HTTPS of the system, for the files that have "urls" in the offer. NULL: the server serves every file. */
    const UrlIo *url_io;
    /* The default hosts for those addresses. With "trusted" NULL the default list is used. The hosts that the
     * player allows go through join_flow_allow_host, never through this field. */
    UrlPolicy url_policy;
    /* The name of the client in the offer request, such as "overrosa 0.1.0" (at most 32 characters). */
    const char *client_name;
    uint8_t client_version[3];
    /* 1 when this client can load maps. */
    int can_load_maps;
    /* 1 when this client reads the game packets of slice S2 (a sound or a widget of a mod). */
    int reads_game_packets;
    /* The limits of this client. */
    OfferLimits limits;
    /* Called now and then while the flow waits for the server (it can run in another thread than the
     * game). Return nonzero to stop the wait. Can be NULL. */
    int (*cancel)(void *user, size_t got, size_t total);
    void *cancel_user;
} JoinHooks;

typedef struct JoinFlow {
    JoinHooks hooks;
    JoinState state;
    char server_host[JOIN_HOST_SIZE];
    WireRing ring;
    char session[17];
    uint8_t answer[WIRE_ANSWER_SIZE];
    Offer offer;
    int have_offer;
    SessionChoice choice;
    char error[JOIN_ERROR_SIZE];
    /* The file that a failed download stopped at (an index of the offer), or -1. */
    int failed_mod;
    int failed_file;
    /* 1 when every file of the choice is in the cache (join_flow_download_files ended well). */
    int files_ready;
    /* 1 when the image of the server is in the cache. */
    int icon_ready;
    /* The hosts that the player trusts (the file trusted.txt) or allowed for this join. */
    char allowed[JOIN_MAX_ALLOWED][URL_HOST_MAX + 1];
    int allowed_count;
} JoinFlow;

/* A host in the addresses of the files that the join must download, that the client does not trust yet. */
typedef struct JoinSource {
    char host[URL_HOST_MAX + 1];
    /* The files that have an address at this host, and their size. */
    int files;
    uint64_t bytes;
} JoinSource;

/* Start a join. "server_host" is the address of the server as text (a number). "enabled" is 0 when the
 * option overrosa=0 is set. Return 0 when a hook is missing. */
int join_flow_start(JoinFlow *flow, const JoinHooks *hooks, const char *server_host, int enabled);

/* Let the client use a host for the addresses of the files (a host that the player trusts, or that the player
 * allowed on the screen). The name must be a plain host name. Return 1 when the host is in the list. */
int join_flow_allow_host(JoinFlow *flow, const char *host);

/* The hosts of the files that the choice still needs, that are not in the default list and that the player did not
 * allow. A file has the host of each of its addresses in the list. Return the number of hosts (at most "max"). Call
 * it in the consent state, before the download. */
int join_flow_sources(const JoinFlow *flow, const SessionChoice *choice, JoinSource *out, int max);

/* Free the offer and end the session layer. */
void join_flow_end(JoinFlow *flow);

/* Give the flow a packet of the game port. "from_server" says that it came from the address and port
 * of the server (the caller checks, because the flow does not see the sender). Return 1 when the flow
 * used the packet (a ring or an answer type), so the game must not read it. A ring from another sender
 * is used up and ignored. */
int join_flow_packet(JoinFlow *flow, int from_server, const uint8_t *packet, size_t length);

/* The game got its reply (type 6) from the server. When no ring came before it, this is a server
 * without OverRosa. */
void join_flow_game_reply(JoinFlow *flow);

/* Say if the game may send its join now. */
int join_flow_join_allowed(const JoinFlow *flow);

/* After the answer: ask the host for the offer. It resends the answer when the host says that it does
 * not know the session (a lost packet). The state becomes JOIN_CONSENT (the offer is in), JOIN_NONE,
 * JOIN_INCOMPATIBLE or JOIN_FAILED. Return the new state. */
JoinState join_flow_get_offer(JoinFlow *flow);

/* The player chose. Download what is missing, and then start the session layer. This is
 * join_flow_download_files and join_flow_activate in one call (the tests and the probe use it). "progress" is called with
 * the bytes done, the bytes of all, and the index of the file in the list of missing files. Return
 * nonzero from it to cancel. The state becomes JOIN_READY on success. On an error the state stays
 * JOIN_CONSENT with the text in "error" and the file in failed_mod and failed_file, so the caller can
 * call this again (Try again) or leave. A canceled call leaves the same state. Return the state. */
JoinState join_flow_download(JoinFlow *flow, const SessionChoice *choice,
                             int (*progress)(void *user, uint64_t done, uint64_t total, int file),
                             void *progress_user);

/* The first half of join_flow_download: get the files that the cache lacks. It touches only the flow and the
 * cache, so it can run in another thread (see join_task.h). The state stays JOIN_CONSENT. When it ends well,
 * files_ready is 1. On an error or a Cancel the text is in "error". */
JoinState join_flow_download_files(JoinFlow *flow, const SessionChoice *choice,
                                   int (*progress)(void *user, uint64_t done, uint64_t total, int file),
                                   void *progress_user);

/* The second half: check the files once more and start the session layer of the asset core. It changes what
 * the game reads, so call it from the thread of the game. The state becomes JOIN_READY. */
JoinState join_flow_activate(JoinFlow *flow);

/* The player canceled in the consent state or during the download: join the server with the default files.
 * Allowed only when no mod of the offer is required. The files that are in the cache stay there. Return 1
 * and the state becomes JOIN_NONE, or return 0 and change nothing. */
int join_flow_continue_without_files(JoinFlow *flow);

/* Stop the join with a text, and end the session layer if it is on (the files could not be put in use).
 * The state becomes JOIN_FAILED. */
void join_flow_abort(JoinFlow *flow, const char *text);

/* The path of the image of the server in the cache, when it came and passes the check. Return 1 and fill
 * "out", or 0. */
int join_flow_icon_path(const JoinFlow *flow, char *out, size_t size);

/* The text of the offer request that the client sends. For the tests and for the log. */
int join_flow_request_text(const JoinFlow *flow, char *out, size_t size);

#endif /* SR_JOIN_FLOW_H */
