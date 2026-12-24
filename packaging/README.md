# Packages

Status: subsequent work. `make rpm`, `make deb` and `make tcz` are not complete.

| Directory | Package | Target |
|---|---|---|
| `rpm/` | `libsml.spec`, `sml2mariadb.spec` | Enterprise Linux 8 and 9 |
| `deb/` | `debian/` for sml2mariadb (libsml has its own `debian/` upstream) | Debian 12 and 13 |
| `tcz/` | TCZ extension with a static libsml | piCore 17 (armhf) |
