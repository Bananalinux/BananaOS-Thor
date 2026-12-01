# wowf-login: the WoW Forever sign-in, encrypted on the device (docs/WOWF-LOGIN.md). Against OpenSSL's libcrypto
# (ROCKNIX ships libcrypto.so.3; the sideload builds it with the Buildroot cross compiler: tools/rocknix-sideload.sh).
CC ?= gcc
CFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
CRYPTO_CFLAGS ?= $(shell $(PKG_CONFIG) --cflags libcrypto 2>/dev/null)
CRYPTO_LIBS ?= $(shell $(PKG_CONFIG) --libs libcrypto 2>/dev/null || echo -lcrypto)
override CFLAGS += -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -D_FORTIFY_SOURCE=2 -fstack-protector-strong
override LDFLAGS += -Wl,-z,relro,-z,now
# (OUT: the host test builds its own copy, so a cross build here is never run on the PC, nor overwritten)
OUT ?= wowf-login
all: $(OUT)
$(OUT): wowf-login.c
	$(CC) $(CFLAGS) $(CRYPTO_CFLAGS) $(LDFLAGS) -o $@ $< $(CRYPTO_LIBS)
install:
	install -D -m 755 wowf-login $(DESTDIR)/usr/libexec/banana/wowf-login
check:
	sh ../tests/wowf-login-test.sh
clean:
	rm -f wowf-login
.PHONY: all install check clean
