/* The screens of the OverRosa join: the consent screen, the progress of the download, the message for an
 * incompatible server and the message for a file that fails the check. The connect screen (front.c) calls
 * these functions each frame. The text and the rules are in docs/consent-screen.md. The network work runs
 * in a thread (overrosa/join_task.h), so the screen never waits for the server. */
#ifndef CL_MENU_OVERROSA_JOIN_H
#define CL_MENU_OVERROSA_JOIN_H

#include <stddef.h>
#include <stdint.h>

#include "overrosa/join_flow.h"
#include "overrosa/join_task.h"

/* The option overrosa= of config.txt. 1 uses OverRosa (the default), 0 ignores every ring. */
extern int cl_overrosa_enabled;

typedef enum OverRosaPhase {
    OR_PHASE_IDLE,        /* waiting for a ring, or a server without OverRosa, or the join goes on as usual */
    OR_PHASE_OFFER,       /* the thread asks the host for the offer */
    OR_PHASE_CONSENT,     /* the consent screen */
    OR_PHASE_INFO,        /* the server has no mods: its information, with Cancel and Join */
    OR_PHASE_DOWNLOAD,    /* the thread gets the files */
    OR_PHASE_DL_FAILED,   /* a file failed: Try again or Cancel */
    OR_PHASE_INCOMPATIBLE,
    OR_PHASE_FAILED,
    OR_PHASE_DONE         /* the files are in use (or none are needed): the join goes on as usual */
} OverRosaPhase;

/* The tabs of the screen of the offer. */
enum { OR_TAB_MODS = 0, OR_TAB_INFO = 1 };

typedef struct OverRosaJoin {
    JoinFlow flow;
    JoinTask *task;
    int started;
    OverRosaPhase phase;
    /* The values that the toggles of the consent screen change. */
    int take[OFFER_MAX_MODS];
    /* The size of the files of the choice "total_choice", when total_known is 1. */
    uint64_t total_bytes;
    SessionChoice total_choice;
    int total_known;
    int remember;
    /* The tab that is on the screen (OR_TAB_MODS or OR_TAB_INFO), and the first row of the table of mods that is on it. */
    int tab;
    int scroll;
    /* The scroll bar of the table: 1 while the player drags the thumb, and where in the thumb the mouse took it. */
    int dragging;
    float grab;
    /* The arrow that the player holds down (-1 up, 1 down, 0 none), and when it scrolls again (SDL ticks). */
    int arrow;
    unsigned arrow_next;
    /* What the server list knows about the server (the pong): players, limit, game type, ping. */
    int list_known, list_players, list_max, list_mode, list_ping;
    char offer_key[65];
    SessionChoice choice;
    int canceled_by_player;
    int leave;
    int icon_loaded;
    char server_name[40];
    int session_started;
} OverRosaJoin;

/* Start the join flow for the server of sr_data_server. */
void overrosa_join_begin(OverRosaJoin *j);

/* End it: stop a task that runs, end the session layer, and load the files of the game again. */
void overrosa_join_end(OverRosaJoin *j);

/* Give the packet that recvpacket just read to the flow. Return 1 when the flow used it (a ring or an
 * answer), so the connect screen must not read it. */
int overrosa_join_packet(OverRosaJoin *j);

/* The reply of the game (type 6) came. */
void overrosa_join_game_reply(OverRosaJoin *j);

/* Say if the two peers agreed on the wide packets (net/packet.h). The answer is final when the game may send its join. */
int overrosa_join_is_wide(const OverRosaJoin *j);

/* Say if the game may send its join, and may take a reply as the start of the game. */
int overrosa_join_allows_join(const OverRosaJoin *j);

/* Say if the OverRosa screen is on, so the connect screen draws nothing of its own. */
int overrosa_join_owns_screen(const OverRosaJoin *j);

/* Build the items of the OverRosa screen (item 0 is an empty item). Call it where the connect screen builds
 * its own items, when overrosa_join_owns_screen says yes. */
void overrosa_join_items(OverRosaJoin *j);

/* Draw the texts of the OverRosa screen. Call it before the items are drawn. */
void overrosa_join_draw(OverRosaJoin *j);

/* Read the buttons, move the join on, and start or end the tasks. Call it each frame, after the input of
 * the menu. Return 1 when the player left (the connect screen must end). */
int overrosa_join_update(OverRosaJoin *j);

/* Text helpers, public for the tests. */
void overrosa_size_text(uint64_t bytes, char *out, size_t size);
void overrosa_safe_text(const char *in, char *out, size_t size);
int overrosa_wrap(const char *text, int width, char lines[][96], int max_lines);

#endif /* CL_MENU_OVERROSA_JOIN_H */
