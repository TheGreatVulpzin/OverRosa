/* From an offer to the files that the game uses. The client has the offer (offer.h), the choice of the
 * player (which mods to take) and the cache (asset_cache.h). This code says which files are missing,
 * and when all are in the cache it puts the mods in the session layer of the asset core. It has no
 * dependency on the game. See docs/client-cache.md. */
#ifndef SR_SESSION_FILES_H
#define SR_SESSION_FILES_H

#include <stdint.h>

#include "offer.h"

/* The choice of the player: one byte for each mod of the offer, 1 to take the mod. The mods that are
 * `required` must be taken. */
typedef struct SessionChoice {
    unsigned char take[OFFER_MAX_MODS];
} SessionChoice;

/* A file that the client must download. "mod" is SESSION_RECORDS for the records file of the offer. */
#define SESSION_RECORDS OFFER_MAX_MODS
typedef struct SessionNeed {
    int mod;
    int file;
} SessionNeed;

/* The file of the offer that a need names. */
const OfferFile *session_file(const Offer *offer, SessionNeed need);

/* Take every mod. */
SessionChoice session_take_all(const Offer *offer);

/* Say if a choice is allowed: every required mod is taken. */
int session_choice_ok(const Offer *offer, const SessionChoice *choice);

/* The sum of the sizes of the records file and of the files of the taken mods. A file that two mods share counts once. The function sorts the files, so
 * a screen calls it when the choice changes and not in each frame. Return 0 when the memory fails. */
uint64_t session_chosen_bytes(const Offer *offer, const SessionChoice *choice);

/* The records file and the files of the taken mods that are not in the cache (or are in it but fail the check). A file that
 * two mods share is listed once. "needs" gets the first "max" of them. "total_bytes" gets the sum of the
 * sizes of all of them. Return the number of missing files (it can be above "max"), or -1 when the
 * choice is not allowed. */
int session_missing(const Offer *offer, const SessionChoice *choice, SessionNeed *needs, int max, uint64_t *total_bytes);

/* Check the records file and every file of the taken mods in the cache, then start the session layer of the asset core with
 * these mods, in the order of the offer. Return the number of mods in the session, or -1 when the
 * choice is not allowed, a file is missing or does not pass the check, or the asset core refuses a mod.
 * Nothing stays active after an error. */
int session_activate(const Offer *offer, const SessionChoice *choice);

/* The name that the offer of the session gives to a mod, or NULL. */
const char *session_mod_name(const char *id);

/* The player leaves the server: the session layer goes away. */
void session_leave(void);

/* Remove old files of the cache above its limit. The files of the session are never removed. */
void session_trim_cache(const Offer *offer, const SessionChoice *choice);

#endif /* SR_SESSION_FILES_H */
