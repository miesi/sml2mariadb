# make tcz: build sml2mariadb.tcz for piCore / Tiny Core Linux into packaging/tcz/out/.
# Run it on piCore with these extensions: compiletc, mariadb-dev, squashfs-tools, git, curl.
# The top Makefile makes the source tarballs in build/ first.
#
# libsml and the MariaDB client are linked statically (libmariadbclient.a of mariadb-dev):
# the shared libmariadb of piCore is in mariadb-client.tcz, which needs perl5.tcz.
# libmariadbclient.a of piCore 17 needs OpenSSL 1.1, but libssl.a is OpenSSL 3.
# Thus OpenSSL 1.1 is shared (openssl-1.1.1.tcz) and zlib is static.
# Use GNU binutils: /usr/local/bin must be before /usr/bin (busybox ar cannot make
# archives). A login shell on piCore has this order, "ssh host make ..." does not.
export PATH := /usr/local/bin:$(PATH)
VERSION        ?= 0.1.0
LIBSML_VERSION ?= 1.1.5
TOP             = $(abspath ../..)
OUT             = $(abspath out)
SRC             = $(OUT)/sml2mariadb-$(VERSION)
STAGE           = $(OUT)/stage
MYSQL_DIR      ?= /usr/local/mysql
MARIADB_CFLAGS ?= -I$(MYSQL_DIR)/include/mysql
MARIADB_LIBS   ?= $(MYSQL_DIR)/lib/libmariadbclient.a /usr/local/lib/libssl.so.1.1 \
                  /usr/local/lib/libcrypto.so.1.1 /usr/lib/libz.a -lpthread -ldl -lm
# runtime dependencies of the static MariaDB client
TCZ_DEPS       ?= openssl-1.1.1.tcz
MAKE_ARGS       = LIBSML=bundled MARIADB_CFLAGS="$(MARIADB_CFLAGS)" MARIADB_LIBS="$(MARIADB_LIBS)"

all:
	rm -rf $(OUT)
	mkdir -p $(STAGE)
	tar -C $(OUT) -xzf $(TOP)/build/sml2mariadb-$(VERSION).tar.gz
	mkdir -p $(SRC)/build
	cp -p $(TOP)/build/libsml-$(LIBSML_VERSION).tar.gz $(SRC)/build/
	$(MAKE) -C $(SRC) $(MAKE_ARGS) check
	$(MAKE) -C $(SRC) $(MAKE_ARGS) sml2mariadb
	install -D -m 0755 $(SRC)/sml2mariadb $(STAGE)/usr/local/sbin/sml2mariadb
	install -D -m 0755 sml2mariadb-run $(STAGE)/usr/local/sbin/sml2mariadb-run
	install -D -m 0755 sml2mariadb.init $(STAGE)/usr/local/etc/init.d/sml2mariadb
	install -D -m 0644 $(SRC)/etc/example.conf $(STAGE)/usr/local/share/doc/sml2mariadb/example.conf
	install -D -m 0644 $(SRC)/etc/my.cnf.example $(STAGE)/usr/local/share/doc/sml2mariadb/my.cnf.example
	install -D -m 0644 $(SRC)/README.md $(STAGE)/usr/local/share/doc/sml2mariadb/README.md
	install -D -m 0644 $(SRC)/LICENSE $(STAGE)/usr/local/share/doc/sml2mariadb/LICENSE
	mksquashfs $(STAGE) $(OUT)/sml2mariadb.tcz -noappend -all-root -quiet
	cd $(OUT) && md5sum sml2mariadb.tcz > sml2mariadb.tcz.md5.txt
	cd $(STAGE) && find . -type f -o -type l | sed 's,^\.,,' | sort > $(OUT)/sml2mariadb.tcz.list
	printf '%s\n' $(TCZ_DEPS) > $(OUT)/sml2mariadb.tcz.dep
	sed -e 's/@VERSION@/$(VERSION)/' -e "s/@SIZE@/$$(du -k $(OUT)/sml2mariadb.tcz | cut -f1)K/" \
	  -e "s,@DATE@,$$(date +%Y/%m/%d)," sml2mariadb.tcz.info.in > $(OUT)/sml2mariadb.tcz.info
	@ls -l $(OUT)/sml2mariadb.tcz*
