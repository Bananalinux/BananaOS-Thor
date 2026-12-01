CC ?= gcc
CFLAGS ?= -O2
override CFLAGS += -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation
all: banana-thermald
banana-thermald: banana-thermald.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
install:
	install -D -m 755 banana-thermald $(DESTDIR)/usr/sbin/banana-thermald
check: banana-thermald
	sh tests/run.sh
clean:
	rm -f banana-thermald
.PHONY: all install check clean
