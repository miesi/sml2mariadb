# sml2mariadb - read SML from an IR head and write the values into MariaDB.
#
#   make                         build with the system libsml (pkg-config "sml")
#   make LIBSML=bundled          download libsml $(LIBSML_VERSION), examine the SHA256
#                                and link it statically (old Debian, piCore)
#   make check                   unit tests, no hardware, no database
#   make check-db                integration test, needs SML2MARIADB_IT_DEFAULTS_FILE
#   make install DESTDIR=...     install into DESTDIR
#   make pkg                     make rpm, make deb or make tcz, from /etc/os-release
#
# Spec: docs/spec.md

VERSION      = 0.1.0
PREFIX      ?= /usr
SBINDIR     ?= $(PREFIX)/sbin
SYSCONFDIR  ?= /etc
UNITDIR     ?= /usr/lib/systemd/system
MANDIR      ?= $(PREFIX)/share/man
DOCDIR      ?= $(PREFIX)/share/doc/sml2mariadb

PKG_CONFIG  ?= pkg-config
CC          ?= cc
CFLAGS      ?= -O2 -g
# _DEFAULT_SOURCE: poll, fmemopen, clock_gettime with -std=c99 (glibc)
CFLAGS      += -std=c99 -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE -Wall -Wextra \
               -DSML2MARIADB_VERSION='"$(VERSION)"'

UNAME := $(shell uname -s)
ifeq ($(UNAME),Darwin)
UUID_LIBS =
else
UUID_LIBS = -luuid
endif

# libsml: system library or a static copy of the release tarball
LIBSML          ?= system
LIBSML_VERSION   = 1.1.5
LIBSML_SHA256    = 58dbc19edab0122e28676acc62e456f964c71894b10ed55058bcab3f4e3a8cc7
LIBSML_URL       = https://github.com/volkszaehler/libsml/archive/refs/tags/v$(LIBSML_VERSION).tar.gz
LIBSML_SRC       = build/libsml-$(LIBSML_VERSION)
LIBSML_A         = $(LIBSML_SRC)/sml/lib/libsml.a

ifeq ($(LIBSML),bundled)
SML_CFLAGS = -I$(LIBSML_SRC)/sml/include
SML_LIBS   = $(LIBSML_A) $(UUID_LIBS)
SML_DEP    = $(LIBSML_A)
else
# sml.pc gives -I<includedir>/sml, but the headers use <sml/...>, so add <includedir>.
SML_CFLAGS = $(shell $(PKG_CONFIG) --cflags sml) \
             -I$(shell $(PKG_CONFIG) --variable=includedir sml)
SML_LIBS   = $(shell $(PKG_CONFIG) --libs sml)
SML_DEP    =
endif

MARIADB_CFLAGS ?= $(shell $(PKG_CONFIG) --cflags libmariadb 2>/dev/null || mariadb_config --cflags)
MARIADB_LIBS   ?= $(shell $(PKG_CONFIG) --libs libmariadb 2>/dev/null || mariadb_config --libs)

ALL_CFLAGS = $(CFLAGS) $(SML_CFLAGS) $(MARIADB_CFLAGS)
LIBS       = $(SML_LIBS) $(MARIADB_LIBS) -lm

CORE_OBJS = src/obis.o src/config.o src/frame.o src/ring.o src/decode.o
OBJS      = $(CORE_OBJS) src/db.o src/serial.o src/log.o src/main.o

.PHONY: all check check-db install clean distclean pkg rpm deb tcz dist

all: sml2mariadb

sml2mariadb: $(SML_DEP) $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

src/%.o: src/%.c src/*.h $(SML_DEP)
	$(CC) $(ALL_CFLAGS) -c -o $@ $<

tests/run_tests: $(SML_DEP) $(CORE_OBJS) tests/test_main.c tests/t.h
	$(CC) $(ALL_CFLAGS) -o $@ tests/test_main.c $(CORE_OBJS) $(SML_LIBS) -lm

check: tests/run_tests
	./tests/run_tests

check-db: sml2mariadb
	./tests/check_db.sh

$(LIBSML_A):
	mkdir -p build
	curl -fsSL -o build/libsml-$(LIBSML_VERSION).tar.gz $(LIBSML_URL)
	echo "$(LIBSML_SHA256)  build/libsml-$(LIBSML_VERSION).tar.gz" | sha256sum -c - 2>/dev/null || \
	  echo "$(LIBSML_SHA256)  build/libsml-$(LIBSML_VERSION).tar.gz" | shasum -a 256 -c -
	tar -C build -xzf build/libsml-$(LIBSML_VERSION).tar.gz
	$(MAKE) -C $(LIBSML_SRC)/sml lib/libsml.a

install: sml2mariadb
	install -D -m 0755 sml2mariadb $(DESTDIR)$(SBINDIR)/sml2mariadb
	install -D -m 0644 systemd/sml2mariadb@.service $(DESTDIR)$(UNITDIR)/sml2mariadb@.service
	install -D -m 0644 etc/example.conf $(DESTDIR)$(DOCDIR)/example.conf
	install -D -m 0644 etc/my.cnf.example $(DESTDIR)$(DOCDIR)/my.cnf.example
	install -D -m 0644 README.md $(DESTDIR)$(DOCDIR)/README.md
	install -d -m 0755 $(DESTDIR)$(SYSCONFDIR)/sml2mariadb

dist:
	mkdir -p build
	git archive --format=tar.gz --prefix=sml2mariadb-$(VERSION)/ \
	  -o build/sml2mariadb-$(VERSION).tar.gz HEAD

pkg:
	@. /etc/os-release; case " $$ID $$ID_LIKE " in \
	  *" rhel "*|*" fedora "*|*" centos "*|*" ol "*) $(MAKE) rpm ;; \
	  *" debian "*|*" ubuntu "*|*" raspbian "*) $(MAKE) deb ;; \
	  *) if [ -d /usr/local/tce.installed ]; then $(MAKE) tcz; \
	     else echo "unknown OS $$ID, use make rpm, make deb or make tcz"; exit 1; fi ;; \
	esac

rpm deb tcz:
	$(MAKE) -C packaging/$@ VERSION=$(VERSION) LIBSML_VERSION=$(LIBSML_VERSION) \
	  LIBSML_SHA256=$(LIBSML_SHA256)

clean:
	rm -f sml2mariadb src/*.o tests/run_tests

distclean: clean
	rm -rf build
