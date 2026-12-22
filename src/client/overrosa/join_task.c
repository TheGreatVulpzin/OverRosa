/* The network work of the join in its own thread. See join_task.h. */
#include "join_task.h"

#include <stdlib.h>
#include <string.h>

#include <windows.h>

struct JoinTask {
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
    uint8_t queue[4][JOIN_ANSWER_ROOM];
    size_t queue_length[4];
    int queued;
    void (*original_send)(void *context, const void *data, size_t length);
    void *original_context;
};

/* The flow calls this from the thread of the task: keep the packet for the thread of the game. */
static void queue_udp(void *context, const void *data, size_t length)
{
    JoinTask *task = context;

    EnterCriticalSection(&task->lock);
    if (length <= sizeof task->queue[0] && task->queued < 4) {
        memcpy(task->queue[task->queued], data, length);
        task->queue_length[task->queued] = length;
        task->queued++;
    }
    LeaveCriticalSection(&task->lock);
}

/* Called now and then while the flow waits (in the thread of the task). */
static int on_wait(void *context, size_t got, size_t total)
{
    JoinTask *task = context;

    (void)got;
    (void)total;
    return InterlockedCompareExchange(&task->cancel, 0, 0) != 0;
}

static int on_files(void *context, uint64_t done, uint64_t total, int file)
{
    JoinTask *task = context;

    EnterCriticalSection(&task->lock);
    task->done = done;
    task->total = total;
    task->file = file;
    LeaveCriticalSection(&task->lock);
    return InterlockedCompareExchange(&task->cancel, 0, 0) != 0;
}

static DWORD WINAPI task_main(LPVOID parameter)
{
    JoinTask *task = parameter;

    if (task->kind == JOIN_TASK_OFFER)
        join_flow_get_offer(task->flow);
    else
        join_flow_download_files(task->flow, &task->choice, on_files, task);
    InterlockedExchange(&task->running, 0);
    return 0;
}

JoinTask *join_task_start(JoinFlow *flow, JoinTaskKind kind, const SessionChoice *choice)
{
    JoinTask *task;

    if (flow == NULL || (kind == JOIN_TASK_DOWNLOAD && choice == NULL))
        return NULL;
    task = calloc(1, sizeof *task);
    if (task == NULL)
        return NULL;
    task->flow = flow;
    task->kind = kind;
    if (kind == JOIN_TASK_DOWNLOAD)
        task->choice = *choice;
    InitializeCriticalSection(&task->lock);
    task->lock_valid = 1;
    /* From now on the flow sends its packets to the queue, and it checks for Cancel while it waits. */
    task->original_send = flow->hooks.send_udp;
    task->original_context = flow->hooks.context;
    flow->hooks.send_udp = queue_udp;
    flow->hooks.context = task;
    flow->hooks.cancel = on_wait;
    flow->hooks.cancel_user = task;
    task->running = 1;
    task->thread = CreateThread(NULL, 0, task_main, task, 0, NULL);
    if (task->thread == NULL) {
        flow->hooks.send_udp = task->original_send;
        flow->hooks.context = task->original_context;
        flow->hooks.cancel = NULL;
        flow->hooks.cancel_user = NULL;
        DeleteCriticalSection(&task->lock);
        free(task);
        return NULL;
    }
    return task;
}

int join_task_running(JoinTask *task)
{
    return task != NULL && task->thread != NULL && InterlockedCompareExchange(&task->running, 0, 0) != 0;
}

void join_task_progress(JoinTask *task, uint64_t *done, uint64_t *total, int *file)
{
    if (task == NULL) {
        if (done != NULL)
            *done = 0;
        if (total != NULL)
            *total = 0;
        if (file != NULL)
            *file = 0;
        return;
    }
    if (task->lock_valid)
        EnterCriticalSection(&task->lock);
    if (done != NULL)
        *done = task->done;
    if (total != NULL)
        *total = task->total;
    if (file != NULL)
        *file = task->file;
    if (task->lock_valid)
        LeaveCriticalSection(&task->lock);
}

void join_task_cancel(JoinTask *task)
{
    if (task != NULL)
        InterlockedExchange(&task->cancel, 1);
}

void join_task_pump(JoinTask *task)
{
    uint8_t packet[4][JOIN_ANSWER_ROOM];
    size_t length[4];
    int count, i;

    if (task == NULL || !task->lock_valid)
        return;
    EnterCriticalSection(&task->lock);
    count = task->queued;
    memcpy(packet, task->queue, sizeof packet);
    memcpy(length, task->queue_length, sizeof length);
    task->queued = 0;
    LeaveCriticalSection(&task->lock);
    for (i = 0; i < count; i++)
        if (task->original_send != NULL)
            task->original_send(task->original_context, packet[i], length[i]);
}

void join_task_wait(JoinTask *task)
{
    if (task == NULL || task->thread == NULL)
        return;
    WaitForSingleObject(task->thread, INFINITE);
    CloseHandle(task->thread);
    task->thread = NULL;
    /* Packets that were queued at the end still go out. Then the flow has its own hooks again. */
    join_task_pump(task);
    task->flow->hooks.send_udp = task->original_send;
    task->flow->hooks.context = task->original_context;
    task->flow->hooks.cancel = NULL;
    task->flow->hooks.cancel_user = NULL;
    task->lock_valid = 0;
    DeleteCriticalSection(&task->lock);
}

void join_task_free(JoinTask *task)
{
    if (task == NULL)
        return;
    join_task_wait(task);
    free(task);
}
