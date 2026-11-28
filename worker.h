#ifndef WORKER_H
#define WORKER_H

#include "queue.h"
#include <stdatomic.h>

typedef struct
{
    TaskQueue *queue;
    atomic_int *has_errors;
} WorkerContext;

void *worker_thread(void *argument);

#endif
