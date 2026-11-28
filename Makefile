CC = gcc
CFLAGS = -Wall -Wextra -Wpedantic -std=c11 -pthread

TARGET = sync_app
SOURCES = main.c queue.c file_sync.c traverse.c worker.c

all:
	$(CC) $(CFLAGS) $(SOURCES) -o $(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all clean
