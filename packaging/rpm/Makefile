# make rpm: build the RPMs of libsml and sml2mariadb into packaging/rpm/out/.
# The top Makefile makes the source tarballs in build/ first.
VERSION        ?= 0.1.0
LIBSML_VERSION ?= 1.1.5
TOP             = $(abspath ../..)
OUT             = $(abspath out)

all:
	mkdir -p $(OUT)/SOURCES
	cp -p $(TOP)/build/sml2mariadb-$(VERSION).tar.gz $(TOP)/build/libsml-$(LIBSML_VERSION).tar.gz \
	  $(OUT)/SOURCES/
	rpmbuild --define "_topdir $(OUT)" -ba libsml.spec
	rpmbuild --define "_topdir $(OUT)" --define "pkg_version $(VERSION)" -ba sml2mariadb.spec
	@find $(OUT)/RPMS $(OUT)/SRPMS -name '*.rpm' | sort
