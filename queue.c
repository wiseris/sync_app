#define _POSIX_C_SOURCE 200809L

#include "queue.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int queue_init(TaskQueue *queue)
{
    queue->head = 0;
    queue->tail = 0;
    queue->count = 0;
    queue->closed = 0;

    int result = pthread_mutex_init(&queue->mutex, NULL);
    if (result != 0)
    {
        fprintf(stderr, "pthread_mutex_init: %s\n", strerror(result));
        return -1;
    }

    result = pthread_cond_init(&queue->not_empty, NULL);
    if (result != 0)
    {
        fprintf(stderr, "pthread_cond_init: %s\n", strerror(result));
        pthread_mutex_destroy(&queue->mutex);
        return -1;
    }

    result = pthread_cond_init(&queue->not_full, NULL);
    if (result != 0)
    {
        fprintf(stderr, "pthread_cond_init: %s\n", strerror(result));
        pthread_cond_destroy(&queue->not_empty);
        pthread_mutex_destroy(&queue->mutex);
        return -1;
    }

    return 0;
}

int queue_push(TaskQueue *queue, const char *source, const char *destination)
{
    char *source_copy = strdup(source);
    if (source_copy == NULL)
    {
        perror("strdup");
        return -1;
    }

    char *destination_copy = strdup(destination);
    if (destination_copy == NULL)
    {
        perror("strdup");
        free(source_copy);
        return -1;
    }

    pthread_mutex_lock(&queue->mutex);

    while (queue->count == QUEUE_CAPACITY && !queue->closed)
        pthread_cond_wait(&queue->not_full, &queue->mutex);

    if (queue->closed)
    {
        pthread_mutex_unlock(&queue->mutex);
        free(source_copy);
        free(destination_copy);
        return -1;
    }

    queue->tasks[queue->tail].source = source_copy;
    queue->tasks[queue->tail].destination = destination_copy;
    queue->tail = (queue->tail + 1) % QUEUE_CAPACITY;
    queue->count++;

    pthread_cond_signal(&queue->not_empty);
    pthread_mutex_unlock(&queue->mutex);

    return 0;
}

/* Returns 1 when a task was received, 0 when the closed queue is empty. */
int queue_pop(TaskQueue *queue, Task *task)
{
    pthread_mutex_lock(&queue->mutex);

    while (queue->count == 0 && !queue->closed)
        pthread_cond_wait(&queue->not_empty, &queue->mutex);

    if (queue->count == 0 && queue->closed)
    {
        pthread_mutex_unlock(&queue->mutex);
        return 0;
    }

    *task = queue->tasks[queue->head];
    queue->head = (queue->head + 1) % QUEUE_CAPACITY;
    queue->count--;

    pthread_cond_signal(&queue->not_full);
    pthread_mutex_unlock(&queue->mutex);

    return 1;
}

void queue_close(TaskQueue *queue)
{
    pthread_mutex_lock(&queue->mutex);
    queue->closed = 1;
    pthread_cond_broadcast(&queue->not_empty);
    pthread_cond_broadcast(&queue->not_full);
    pthread_mutex_unlock(&queue->mutex);
}

void queue_destroy(TaskQueue *queue)
{
    for (size_t i = 0; i < queue->count; i++)
    {
        size_t index = (queue->head + i) % QUEUE_CAPACITY;
        free(queue->tasks[index].source);
        free(queue->tasks[index].destination);
    }

    pthread_cond_destroy(&queue->not_empty);
    pthread_cond_destroy(&queue->not_full);
    pthread_mutex_destroy(&queue->mutex);
}
