/* The network work of the join in its own thread, so the screen never waits for the server. The thread
 * runs the part of the join flow that waits (join_flow_get_offer, or join_flow_download_files). The
 * thread of the game starts it, reads the progress each frame, can cancel it, and when it ends it calls
 * join_flow_activate (that part changes what the game reads, so it stays in the thread of the game).
 *
 * While a task runs, only the task touches the JoinFlow. The game does not read the flow until
 * join_task_wait returns. The UDP packet that the flow wants to send (the answer again) goes to a
 * queue, and join_task_pump sends it from the thread of the game: the answer must leave from the same
 * socket as the join, and the buffers of the game are not for two threads. See docs/client-join.md.
 */
#ifndef SR_JOIN_TASK_H
#define SR_JOIN_TASK_H

#include <stdint.h>

#include <windows.h>

#include "join_flow.h"

typedef enum JoinTaskKind { JOIN_TASK_OFFER, JOIN_TASK_DOWNLOAD } JoinTaskKind;

typedef struct JoinTask {
    JoinFlow *flow;
    JoinTaskKind kind;
    SessionChoice choice;
    HANDLE thread;
    CRITICAL_SECTION lock;
    /* 1 while the lock exists (from the start until the wait). */
    int lock_valid;
    volatile LONG running;
    volatile LONG cancel;
    uint64_t done;
    uint64_t total;
    int file;
    /* The packets that the flow wants to send. */
    uint8_t queue[4][WIRE_ANSWER_SIZE];
    int queued;
    void (*original_send)(void *context, const void *data, size_t length);
    void *original_context;
} JoinTask;

/* Start a task. For JOIN_TASK_DOWNLOAD, "choice" is the choice of the player. Return 0 when the thread
 * cannot start (the flow is not touched then). The flow must be in the right state (answered for an offer,
 * consent for a download). */
int join_task_start(JoinTask *task, JoinFlow *flow, JoinTaskKind kind, const SessionChoice *choice);

/* Say if the thread still runs. */
int join_task_running(JoinTask *task);

/* The bytes done, the bytes of all, and the index of the file in the list of missing files. Safe to call
 * while the task runs, and after the wait (the last values). */
void join_task_progress(JoinTask *task, uint64_t *done, uint64_t *total, int *file);

/* Ask the thread to stop. The call returns at once. The thread stops after its next wait slice (about
 * 200 ms), or after the connect that is in progress (at most 5 seconds). */
void join_task_cancel(JoinTask *task);

/* Send the packets that the flow queued, with the send function of the game. Call it each frame, in the
 * thread of the game. */
void join_task_pump(JoinTask *task);

/* Wait for the thread to end (at once when it has ended) and give the flow back. Call it before any
 * other use of the flow. Safe to call twice. */
void join_task_wait(JoinTask *task);

#endif /* SR_JOIN_TASK_H */
