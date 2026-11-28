#include "worker.h"
#include "file_sync.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>

void *worker_thread(void *argument)
{
    WorkerContext *context = argument;

    while (1)
    {
        Task task;
        int result = queue_pop(context->queue, &task);

        if (result == 0)
            break;

        printf("[WORKER] Copying: %s\n", task.source);

        if (copy_file(task.source, task.destination) != 0)
            atomic_store(context->has_errors, 1);

        free(task.source);
        free(task.destination);
    }

    return NULL;
}
