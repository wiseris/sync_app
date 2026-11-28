#define _POSIX_C_SOURCE 200809L

#include "file_sync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>

int needs_copy(const char *source, const char *destination)
{
    struct stat source_info;
    struct stat destination_info;

    if (lstat(source, &source_info) != 0)
    {
        perror(source);
        return -1;
    }

    if (lstat(destination, &destination_info) != 0)
    {
        if (errno == ENOENT)
            return 1;

        perror(destination);
        return -1;
    }

    if (!S_ISREG(destination_info.st_mode))
        return 1;

    if (source_info.st_size != destination_info.st_size)
        return 1;

    if (source_info.st_mtim.tv_sec != destination_info.st_mtim.tv_sec ||
        source_info.st_mtim.tv_nsec != destination_info.st_mtim.tv_nsec)
        return 1;

    return 0;
}

int copy_file(const char *source, const char *destination)
{
    int source_fd = open(source, O_RDONLY | O_NOFOLLOW);
    if (source_fd == -1)
    {
        perror(source);
        return -1;
    }

    struct stat source_info;
    if (fstat(source_fd, &source_info) != 0)
    {
        perror("fstat");
        close(source_fd);
        return -1;
    }

    struct stat destination_info;
    if (lstat(destination, &destination_info) == 0)
    {
        if (S_ISLNK(destination_info.st_mode))
        {
            if (unlink(destination) != 0)
            {
                perror(destination);
                close(source_fd);
                return -1;
            }
        }
        else if (!S_ISREG(destination_info.st_mode))
        {
            fprintf(stderr, "%s is not a regular file\n", destination);
            close(source_fd);
            return -1;
        }
    }
    else if (errno != ENOENT)
    {
        perror(destination);
        close(source_fd);
        return -1;
    }

    int destination_fd = open(
        destination,
        O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW,
        source_info.st_mode & 0777
    );

    if (destination_fd == -1)
    {
        perror(destination);
        close(source_fd);
        return -1;
    }

    char buffer[65536];
    int result = 0;

    while (1)
    {
        ssize_t bytes_read = read(source_fd, buffer, sizeof(buffer));

        if (bytes_read == 0)
            break;

        if (bytes_read < 0)
        {
            if (errno == EINTR)
                continue;

            perror("read");
            result = -1;
            break;
        }

        ssize_t total_written = 0;

        while (total_written < bytes_read)
        {
            ssize_t bytes_written = write(
                destination_fd,
                buffer + total_written,
                (size_t)(bytes_read - total_written)
            );

            if (bytes_written < 0 && errno == EINTR)
                continue;

            if (bytes_written <= 0)
            {
                perror("write");
                result = -1;
                break;
            }

            total_written += bytes_written;
        }

        if (result != 0)
            break;
    }

    if (result == 0)
    {
        struct timespec times[2];
        times[0] = source_info.st_atim;
        times[1] = source_info.st_mtim;

        if (fchmod(destination_fd, source_info.st_mode & 07777) != 0)
        {
            perror("fchmod");
            result = -1;
        }

        if (futimens(destination_fd, times) != 0)
        {
            perror("futimens");
            result = -1;
        }
    }

    if (close(source_fd) != 0)
    {
        perror("close source");
        result = -1;
    }

    if (close(destination_fd) != 0)
    {
        perror("close destination");
        result = -1;
    }

    return result;
}

static int read_link_value(const char *path, char **value)
{
    struct stat info;

    if (lstat(path, &info) != 0)
    {
        perror(path);
        return -1;
    }

    size_t capacity = info.st_size > 0 ? (size_t)info.st_size + 1 : 128;
    if (capacity < 128)
        capacity = 128;

    char *buffer = NULL;

    while (1)
    {
        char *new_buffer = realloc(buffer, capacity);
        if (new_buffer == NULL)
        {
            perror("realloc");
            free(buffer);
            return -1;
        }

        buffer = new_buffer;
        ssize_t length = readlink(path, buffer, capacity);

        if (length < 0)
        {
            perror(path);
            free(buffer);
            return -1;
        }

        if ((size_t)length < capacity)
        {
            buffer[length] = '\0';
            *value = buffer;
            return 0;
        }

        if (capacity > (size_t)-1 / 2)
        {
            free(buffer);
            fprintf(stderr, "Symbolic link target is too long: %s\n", path);
            return -1;
        }

        capacity *= 2;
    }
}

int copy_symlink(const char *source, const char *destination)
{
    char *source_target = NULL;

    if (read_link_value(source, &source_target) != 0)
        return -1;

    struct stat destination_info;

    if (lstat(destination, &destination_info) == 0)
    {
        if (S_ISLNK(destination_info.st_mode))
        {
            char *destination_target = NULL;

            if (read_link_value(destination, &destination_target) != 0)
            {
                free(source_target);
                return -1;
            }

            int same = strcmp(source_target, destination_target) == 0;
            free(destination_target);

            if (same)
            {
                free(source_target);
                return 0;
            }
        }
        else if (S_ISDIR(destination_info.st_mode))
        {
            fprintf(stderr, "%s is a directory; cannot replace it with a symbolic link\n",
                    destination);
            free(source_target);
            return -1;
        }

        if (unlink(destination) != 0)
        {
            perror(destination);
            free(source_target);
            return -1;
        }
    }
    else if (errno != ENOENT)
    {
        perror(destination);
        free(source_target);
        return -1;
    }

    int result = symlink(source_target, destination);

    if (result != 0)
        perror(destination);

    free(source_target);
    return result;
}
