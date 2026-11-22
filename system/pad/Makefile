CC ?= gcc
CFLAGS ?= -O2
override CFLAGS += -Wall -Wextra
all: banana-pad
banana-pad: banana-pad.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
install:
	install -D -m 755 banana-pad $(DESTDIR)/usr/libexec/banana/banana-pad
clean:
	rm -f banana-pad
.PHONY: all install clean
