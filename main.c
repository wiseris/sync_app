#define _XOPEN_SOURCE 700
#define _POSIX_C_SOURCE 200809L

#include "queue.h"
#include "traverse.h"
#include "worker.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <sys/stat.h>
#include <stdatomic.h>
#include <pthread.h>

static int is_same_or_child(const char *parent, const char *path)
{
    size_t length = strlen(parent);

    if (strncmp(parent, path, length) != 0)
        return 0;

    return path[length] == '\0' || path[length] == '/';
}

int main(int argc, char *argv[])
{
    if (argc != 3 && argc != 4)
    {
        fprintf(stderr, "Usage: %s <source> <destination> [workers]\n", argv[0]);
        return 1;
    }

    int worker_count = 4;

    if (argc == 4)
    {
        char *end = NULL;
        long value = strtol(argv[3], &end, 10);

        if (*argv[3] == '\0' || *end != '\0' || value < 1 || value > 128)
        {
            fprintf(stderr, "Worker count must be between 1 and 128.\n");
            return 1;
        }

        worker_count = (int)value;
    }

    char source[PATH_MAX];
    char destination[PATH_MAX];

    if (realpath(argv[1], source) == NULL)
    {
        perror(argv[1]);
        return 1;
    }

    if (realpath(argv[2], destination) == NULL)
    {
        perror(argv[2]);
        return 1;
    }

    struct stat source_info;
    struct stat destination_info;

    if (stat(source, &source_info) != 0 || !S_ISDIR(source_info.st_mode))
    {
        fprintf(stderr, "Source must be an existing directory.\n");
        return 1;
    }

    if (stat(destination, &destination_info) != 0 || !S_ISDIR(destination_info.st_mode))
    {
        fprintf(stderr, "Destination must be an existing directory.\n");
        return 1;
    }

    if (is_same_or_child(source, destination) ||
        is_same_or_child(destination, source))
    {
        fprintf(stderr, "Source and destination must not be the same or nested directories.\n");
        return 1;
    }

    printf("Source:      %s\n", source);
    printf("Destination: %s\n", destination);
    printf("Workers:     %d\n\n", worker_count);

    printf("Removing entries that no longer exist...\n");

    if (remove_extra_entries(source, destination) != 0)
    {
        fprintf(stderr, "Could not remove all extra entries. Synchronization stopped.\n");
        return 1;
    }

    TaskQueue queue;

    if (queue_init(&queue) != 0)
    {
        fprintf(stderr, "Could not initialize task queue.\n");
        return 1;
    }

    atomic_int has_errors;
    atomic_init(&has_errors, 0);

    WorkerContext context = {
        .queue = &queue,
        .has_errors = &has_errors
    };

    pthread_t *threads = calloc((size_t)worker_count, sizeof(pthread_t));

    if (threads == NULL)
    {
        perror("calloc");
        queue_destroy(&queue);
        return 1;
    }

    int created = 0;

    for (int i = 0; i < worker_count; i++)
    {
        int result = pthread_create(&threads[i], NULL, worker_thread, &context);

        if (result != 0)
        {
            fprintf(stderr, "pthread_create: %s\n", strerror(result));
            atomic_store(&has_errors, 1);
            break;
        }

        created++;
    }

    int traversal_result = -1;

    if (created == worker_count)
    {
        printf("Scanning source directory...\n");

        traversal_result = traverse_directory(source, destination, &queue);
    }

    queue_close(&queue);

    for (int i = 0; i < created; i++)
    {
        int result = pthread_join(threads[i], NULL);

        if (result != 0)
        {
            fprintf(stderr, "pthread_join: %s\n", strerror(result));
            atomic_store(&has_errors, 1);
        }
    }

    free(threads);
    queue_destroy(&queue);

    if (traversal_result != 0 || atomic_load(&has_errors))
    {
        fprintf(stderr, "\nSynchronization completed with errors.\n");
        return 1;
    }

    printf("\nSynchronization completed successfully.\n");
    return 0;
}
