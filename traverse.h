#ifndef TRAVERSE_H
#define TRAVERSE_H

#include "queue.h"

int remove_extra_entries(const char *source, const char *destination);

int traverse_directory(
    const char *source,
    const char *destination,
    TaskQueue *queue
);

#endif
