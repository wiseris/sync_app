#ifndef QUEUE_H
#define QUEUE_H

#include <pthread.h>
#include <stddef.h>

#define QUEUE_CAPACITY 64

typedef struct
{
    char *source;
    char *destination;
} Task;

typedef struct
{
    Task tasks[QUEUE_CAPACITY];
    size_t head;
    size_t tail;
    size_t count;
    int closed;

    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
} TaskQueue;

int queue_init(TaskQueue *queue);
int queue_push(TaskQueue *queue, const char *source, const char *destination);
int queue_pop(TaskQueue *queue, Task *task);
void queue_close(TaskQueue *queue);
void queue_destroy(TaskQueue *queue);

#endif
