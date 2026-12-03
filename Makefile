CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic
OPEN_FILE_SRC ?=
CORE_SRC = libDisk.c tfs_setup.c tfs_storage.c
HEADERS = libDisk.h tinyFS.h tinyFS_internal.h tinyFS_errno.h

.PHONY: all test clean

all: tinyFSDemo

tinyFSDemo: tinyFSDemo.c $(CORE_SRC) $(OPEN_FILE_SRC) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ tinyFSDemo.c $(CORE_SRC) $(OPEN_FILE_SRC) $(LDLIBS)

test:
	sh run-tests.sh $(OPEN_FILE_SRC)

clean:
	rm -f tinyFSDemo