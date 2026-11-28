#define _POSIX_C_SOURCE 200809L

#include "traverse.h"
#include "file_sync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

static char *join_paths(const char *first, const char *second)
{
    size_t first_length = strlen(first);
    size_t second_length = strlen(second);
    int separator = first_length > 0 && first[first_length - 1] != '/';

    char *result = malloc(first_length + (size_t)separator + second_length + 1);
    if (result == NULL)
    {
        perror("malloc");
        return NULL;
    }

    snprintf(result,
             first_length + (size_t)separator + second_length + 1,
             "%s%s%s",
             first,
             separator ? "/" : "",
             second);

    return result;
}

static int delete_recursive(const char *path)
{
    struct stat info;

    if (lstat(path, &info) != 0)
    {
        if (errno == ENOENT)
            return 0;

        perror(path);
        return -1;
    }

    if (!S_ISDIR(info.st_mode))
    {
        if (unlink(path) != 0)
        {
            perror(path);
            return -1;
        }

        return 0;
    }

    DIR *directory = opendir(path);
    if (directory == NULL)
    {
        perror(path);
        return -1;
    }

    int result = 0;
    struct dirent *entry;

    while (1)
    {
        errno = 0;
        entry = readdir(directory);

        if (entry == NULL)
        {
            if (errno != 0)
            {
                perror("readdir");
                result = -1;
            }
            break;
        }

        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0)
            continue;

        char *child = join_paths(path, entry->d_name);
        if (child == NULL)
        {
            result = -1;
            continue;
        }

        if (delete_recursive(child) != 0)
            result = -1;

        free(child);
    }

    closedir(directory);

    if (rmdir(path) != 0)
    {
        perror(path);
        result = -1;
    }

    return result;
}

static int remove_extra_recursive(
    const char *source,
    const char *destination
)
{
    DIR *directory = opendir(destination);
    if (directory == NULL)
    {
        perror(destination);
        return -1;
    }

    int result = 0;
    struct dirent *entry;

    while (1)
    {
        errno = 0;
        entry = readdir(directory);

        if (entry == NULL)
        {
            if (errno != 0)
            {
                perror("readdir");
                result = -1;
            }
            break;
        }

        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0)
            continue;

        char *source_path = join_paths(source, entry->d_name);
        char *destination_path = join_paths(destination, entry->d_name);

        if (source_path == NULL || destination_path == NULL)
        {
            free(source_path);
            free(destination_path);
            result = -1;
            continue;
        }

        struct stat source_info;
        struct stat destination_info;

        if (lstat(destination_path, &destination_info) != 0)
        {
            perror(destination_path);
            result = -1;
        }
        else if (lstat(source_path, &source_info) != 0)
        {
            if (errno == ENOENT)
            {
                printf("[DELETE] %s\n", destination_path);
                if (delete_recursive(destination_path) != 0)
                    result = -1;
            }
            else
            {
                perror(source_path);
                result = -1;
            }
        }
        else if (S_ISDIR(destination_info.st_mode) &&
                 S_ISDIR(source_info.st_mode))
        {
            if (remove_extra_recursive(source_path, destination_path) != 0)
                result = -1;
        }
        else if (S_ISDIR(destination_info.st_mode) !=
                 S_ISDIR(source_info.st_mode))
        {
            printf("[DELETE] %s\n", destination_path);
            if (delete_recursive(destination_path) != 0)
                result = -1;
        }

        free(source_path);
        free(destination_path);
    }

    closedir(directory);
    return result;
}

int remove_extra_entries(const char *source, const char *destination)
{
    return remove_extra_recursive(source, destination);
}

static int ensure_directory(const char *path)
{
    struct stat info;

    if (lstat(path, &info) == 0)
    {
        if (S_ISDIR(info.st_mode))
            return 0;

        if (delete_recursive(path) != 0)
            return -1;
    }
    else if (errno != ENOENT)
    {
        perror(path);
        return -1;
    }

    if (mkdir(path, 0755) != 0)
    {
        perror(path);
        return -1;
    }

    return 0;
}

static int traverse_recursive(
    const char *source,
    const char *destination,
    TaskQueue *queue
)
{
    DIR *directory = opendir(source);
    if (directory == NULL)
    {
        perror(source);
        return -1;
    }

    int result = 0;
    struct dirent *entry;

    while (1)
    {
        errno = 0;
        entry = readdir(directory);

        if (entry == NULL)
        {
            if (errno != 0)
            {
                perror("readdir");
                result = -1;
            }
            break;
        }

        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0)
            continue;

        char *source_path = join_paths(source, entry->d_name);
        char *destination_path = join_paths(destination, entry->d_name);

        if (source_path == NULL || destination_path == NULL)
        {
            free(source_path);
            free(destination_path);
            result = -1;
            continue;
        }

        struct stat info;

        if (lstat(source_path, &info) != 0)
        {
            perror(source_path);
            result = -1;
        }
        else if (S_ISDIR(info.st_mode))
        {
            if (ensure_directory(destination_path) != 0 ||
                traverse_recursive(source_path, destination_path, queue) != 0)
                result = -1;
        }
        else if (S_ISREG(info.st_mode))
        {
            int copy_result = needs_copy(source_path, destination_path);

            if (copy_result == 1)
            {
                printf("[QUEUE] %s\n", source_path);

                if (queue_push(queue, source_path, destination_path) != 0)
                    result = -1;
            }
            else if (copy_result == -1)
            {
                result = -1;
            }
            else
            {
                printf("[SKIP] %s\n", source_path);
            }
        }
        else if (S_ISLNK(info.st_mode))
        {
            printf("[SYMLINK] %s\n", source_path);

            if (copy_symlink(source_path, destination_path) != 0)
                result = -1;
        }
        else
        {
            printf("[SKIP: unsupported file type] %s\n", source_path);
        }

        free(source_path);
        free(destination_path);
    }

    closedir(directory);
    return result;
}

int traverse_directory(
    const char *source,
    const char *destination,
    TaskQueue *queue
)
{
    return traverse_recursive(source, destination, queue);
}
