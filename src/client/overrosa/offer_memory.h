/* "Remember my choice": the client keeps what the player accepted. The record is the hash of the content
 * of an offer (the mods with their versions, flags and files) and the choice of the optional mods. The
 * next join to a server whose offer has the same hash skips the consent screen. An offer that changed in
 * any file, version or flag has another hash, so the screen shows again. The record has no address, no
 * name and no other data of the server, and a server cannot read it.
 *
 * The file is overrosa/remember.txt: one line for each record, 64 lower case hex digits, a space and
 * two hex digits for the choice. At most 64 lines: the oldest go first. The code reads and writes the
 * disk through a CacheFs (asset_cache.h), so a test gives it a fake disk. */
#ifndef SR_OFFER_MEMORY_H
#define SR_OFFER_MEMORY_H

#include "asset_cache.h"
#include "offer.h"
#include "session_files.h"

#define OFFER_MEMORY_PATH "overrosa/remember.txt"
#define OFFER_MEMORY_MAX 64

/* Set the disk and the path of the file. */
void offer_memory_init(const CacheFs *fs, const char *path);

/* The hash of the content of an offer (64 hex digits and a 0). The message, the image, the plugins and
 * the names of the mods are not in it: they change nothing that the game loads. */
void offer_memory_key(const Offer *offer, char key[65]);

/* Find a record. Return 1 and fill "choice" when the player accepted this offer before. The choice
 * must be allowed for the offer (the required mods are taken), or the record is not used. */
int offer_memory_find(const Offer *offer, const char key[65], SessionChoice *choice);

/* Keep a record, and drop the oldest above OFFER_MEMORY_MAX. Return 1 when the file was written. */
int offer_memory_store(const char key[65], const SessionChoice *choice, int mod_count);

/* Forget a record (the player chose again). */
void offer_memory_forget(const char key[65]);

#endif /* SR_OFFER_MEMORY_H */
