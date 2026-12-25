# Packages

| Directory | Command | Packages | Target | Status |
|---|---|---|---|---|
| `rpm/` | `make rpm` | libsml, libsml-devel, libsml-utils, sml2mariadb | Enterprise Linux 8 and 9 | tested on OL 8.10 and OL 9.8 |
| `deb/` | `make deb` | sml2mariadb | Debian 12 and 13 | tested on Debian 12 and 13 |
| `tcz/` | `make tcz` | sml2mariadb.tcz | piCore 17 (armhf) | in use on a Raspberry Pi Model B, see `tcz/README.md` |

`make pkg` finds the target from `/etc/os-release`.

The sml2mariadb RPM and DEB have libsml compiled in (static). Thus they need no libsml package.
For RPM, `rpmbuild --without bundled_libsml` uses the libsml RPM of `rpm/libsml.spec`.
For Debian, upstream libsml has its own `debian/` directory and release `.deb` files.

## Test in a VM

`tools/vm.sh` starts cloud images with qemu-kvm (no libvirt, no root).
`tools/vm-pkg-test.sh debian12 debian13 el9` builds and installs the packages in the VMs.
