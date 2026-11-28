#ifndef FILE_SYNC_H
#define FILE_SYNC_H

int needs_copy(const char *source, const char *destination);
int copy_file(const char *source, const char *destination);
int copy_symlink(const char *source, const char *destination);

#endif
