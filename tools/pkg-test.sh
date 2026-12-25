#!/bin/bash
# pkg-test.sh - build the package with "make pkg", install it and do a smoke test.
# Run it as a user with sudo in a clean VM, in the top directory of the git tree.
# Usage: tools/pkg-test.sh [--system-libsml]
#   --system-libsml  (EL only) install the libsml RPMs of this build first, then build
#                    sml2mariadb again with the system libsml (rpmbuild --without bundled_libsml)
set -eu
SYSTEM_LIBSML=0
[ "${1:-}" = "--system-libsml" ] && SYSTEM_LIBSML=1

. /etc/os-release
echo "== $PRETTY_NAME"
case " $ID ${ID_LIKE:-} " in
*" rhel "*|*" fedora "*|*" ol "*)
	KIND=rpm
	# mariadb-connector-c-devel is in CodeReady Builder (OL) or CRB (Rocky, Alma)
	sudo dnf -y -q install dnf-plugins-core >/dev/null
	sudo dnf config-manager --enable ol9_codeready_builder 2>/dev/null || \
		sudo dnf config-manager --set-enabled crb 2>/dev/null || true
	sudo dnf -y -q install gcc make rpm-build git tar curl systemd-rpm-macros \
		mariadb-connector-c-devel libuuid-devel >/dev/null
	;;
*" debian "*|*" ubuntu "*)
	KIND=deb
	sudo apt-get -qq update
	sudo DEBIAN_FRONTEND=noninteractive apt-get -qq -y install --no-install-recommends \
		build-essential debhelper libmariadb-dev pkgconf git curl ca-certificates >/dev/null
	;;
*) echo "unknown OS $ID"; exit 1 ;;
esac

make -s distclean
make pkg

if [ $KIND = rpm ]; then
	PKG=$(ls packaging/rpm/out/RPMS/*/sml2mariadb-[0-9]*.rpm)
	sudo dnf -y -q install "$PKG" >/dev/null
	if [ $SYSTEM_LIBSML = 1 ]; then
		echo "== rebuild with the system libsml"
		sudo dnf -y -q install packaging/rpm/out/RPMS/*/libsml-[0-9]*.rpm \
			packaging/rpm/out/RPMS/*/libsml-devel-[0-9]*.rpm \
			packaging/rpm/out/RPMS/*/libsml-utils-[0-9]*.rpm >/dev/null
		rpmbuild --define "_topdir $PWD/packaging/rpm/out" --define "pkg_version 0.1.0" \
			--without bundled_libsml -bb packaging/rpm/sml2mariadb.spec 2>&1 | grep -E 'checks|Wrote'
		rpm -qp --requires packaging/rpm/out/RPMS/*/sml2mariadb-[0-9]*.rpm | grep -E 'libsml|mariadb'
		sml_server - < tests/data/house.bin | grep -m1 '16.7.0'
	fi
else
	PKG=$(ls packaging/deb/out/sml2mariadb_*.deb | grep -v dbgsym)
	sudo DEBIAN_FRONTEND=noninteractive apt-get -qq -y install "./$PKG" >/dev/null
fi

echo "== smoke test of $PKG"
id sml2mariadb
ls -ld /etc/sml2mariadb
systemctl cat sml2mariadb@.service | head -1
/usr/sbin/sml2mariadb -h 2>&1 | tail -1
printf 'device = /dev/null\nchannel = 1-0:16.7.0 5\n' > /tmp/pkg-test.conf
n=$(/usr/sbin/sml2mariadb -c /tmp/pkg-test.conf -n -f tests/data/house.bin 2>/dev/null | wc -l)
[ "$n" -eq 186 ] && echo "ok   dry run: $n values" || { echo "FAIL dry run: $n values"; exit 1; }
echo "== $PRETTY_NAME: OK"
