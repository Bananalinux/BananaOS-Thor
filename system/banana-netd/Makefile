CC ?= gcc
CFLAGS ?= -O2
override CFLAGS += -Wall -Wextra -Wno-unused-parameter
all: banana-netd
banana-netd: banana-netd.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
install:
	install -D -m 755 banana-netd $(DESTDIR)/usr/bin/banana-netd
check: banana-netd
	sh tests/run.sh ./banana-netd
clean:
	rm -f banana-netd
.PHONY: all install check clean
