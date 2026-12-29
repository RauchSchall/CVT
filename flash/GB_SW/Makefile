CC      ?= gcc
CFLAGS  ?= -O2 -Wall -Wextra
TARGETS  = gb_dump gb_write gb_test

all: $(TARGETS)

gb_dump: gb_dump.c
	$(CC) $(CFLAGS) -o $@ $<

gb_write: gb_write.c
	$(CC) $(CFLAGS) -o $@ $<

gb_test: gb_test.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGETS) *.bin

.PHONY: all clean
