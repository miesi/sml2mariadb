# make deb: build the DEB of sml2mariadb into packaging/deb/out/.
# The top Makefile makes the source tarballs in build/ first.
# libsml: use the libsml-dev of Debian 13 or newer, or the .deb files of the
# libsml release on GitHub. This directory builds sml2mariadb only.
VERSION        ?= 0.1.0
LIBSML_VERSION ?= 1.1.5
TOP             = $(abspath ../..)
OUT             = $(abspath out)
SRC             = $(OUT)/sml2mariadb-$(VERSION)

all:
	rm -rf $(OUT)
	mkdir -p $(OUT)
	tar -C $(OUT) -xzf $(TOP)/build/sml2mariadb-$(VERSION).tar.gz
	mkdir -p $(SRC)/build
	cp -p $(TOP)/build/libsml-$(LIBSML_VERSION).tar.gz $(SRC)/build/
	cp -a debian $(SRC)/
	cd $(SRC) && dpkg-buildpackage -us -uc -b
	@ls -1 $(OUT)/*.deb
