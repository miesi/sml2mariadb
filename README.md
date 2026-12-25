# sml2mariadb

sml2mariadb reads SML telegrams from an electricity meter with an optical (IR) head.
It writes the values directly into a MariaDB table with the
[volkszaehler](https://github.com/volkszaehler/volkszaehler.org) schema (`data`).

It replaces the chain vzlogger, HTTP, PHP middleware and database with one small C program.
The volkszaehler frontend and all tools that read the table `data` stay the same.

- One process for each meter (systemd template unit).
- It opens the serial device again after a USB disconnect or when no correct frame comes.
- It examines the CRC of each frame and removes the SML escape sequences.
- It keeps the values in a RAM buffer when the database is not available.
- It does not keep values while the system clock is not synchronized (no real-time clock on a Raspberry Pi).

The full specification is in [docs/spec.md](docs/spec.md).

## Status

| Step | Output | Status |
|---|---|---|
| 1 | MariaDB table `data` | in use since 2026-12-24 |
| 2 | Carbon plaintext protocol | in use since 2026-12-25 |
| 3 | HTTP `/metrics` for Prometheus | subsequent work |

## Dependencies

- [libsml](https://github.com/volkszaehler/libsml) 1.1.5 or newer
- MariaDB Connector/C (`libmariadb`)
- libuuid (for libsml)

## Build (compilation)

Enterprise Linux 8 and 9:

    dnf install gcc make mariadb-connector-c-devel libuuid-devel
    make LIBSML=bundled
    make check

Debian and Raspberry Pi OS:

    apt install build-essential libmariadb-dev uuid-dev
    make LIBSML=bundled
    make check

`LIBSML=bundled` downloads the libsml release tarball and examines the SHA256. Then it attaches libsml statically.
Use this when your Linux system has no libsml or an earlier libsml. Debian 11 and 12 have a version from 2018.
When the system has libsml 1.1.5 or newer with `sml.pc`, use `make` without `LIBSML`.

## Install

    make LIBSML=bundled
    sudo make install PREFIX=/usr
    sudo useradd --system --no-create-home --shell /usr/sbin/nologin --groups dialout sml2mariadb

Make the configuration (one file for each meter):

    sudo install -d -m 0750 -g sml2mariadb /etc/sml2mariadb
    sudo cp /usr/share/doc/sml2mariadb/example.conf /etc/sml2mariadb/house.conf
    sudo cp /usr/share/doc/sml2mariadb/my.cnf.example /etc/sml2mariadb/my.cnf
    sudo chgrp sml2mariadb /etc/sml2mariadb/*
    sudo chmod 0640 /etc/sml2mariadb/*

Edit the device, the channels and the database password. Then make the database user:

    CREATE USER 'sml2mariadb'@'<ip of the reader>' IDENTIFIED BY '...';
    GRANT SELECT (`value`), INSERT, UPDATE ON volkszaehler.data TO 'sml2mariadb'@'<ip of the reader>';

Examine the values without the database (dry run, stop with Ctrl-C):

    sudo -u sml2mariadb sml2mariadb -c /etc/sml2mariadb/house.conf -n

Start the service:

    sudo systemctl enable --now sml2mariadb@house.service
    journalctl -u sml2mariadb@house.service -f

## Carbon

sml2mariadb can also send the values to a Carbon receiver (go-carbon, graphite) with the
plaintext protocol. Set `carbon_host` and `carbon_prefix`. The third field of a `channel` line
is the name in the metric path:

    carbon_host = graphite.example.org
    carbon_prefix = home.meter.house
    channel = 1-0:16.7.0 5 power_w        # home.meter.house.power_w
    channel = 1-0:2.8.1 - production_wh   # Carbon only, not to the database

With `carbon_names = obis`, the path is `<prefix>.obis_1_0_16_7_0`.
Without `defaults_file`, sml2mariadb sends to Carbon only.

A whisper file keeps only one aggregation method. With `carbon_interval = 10`, sml2mariadb
sends the average (`power_w`), the minimum (`power_w_min`) and the maximum (`power_w_max`)
for each 10 seconds. Use a storage schema with 10 seconds as the first retention and the
usual aggregation rules for `_min$` and `_max$`:

    # storage-schemas.conf
    [home_meter]
    pattern = ^home\.meter\.
    retentions = 10s:14d,1m:180d,5m:2y,1h:10y

    # storage-aggregation.conf
    [min]
    pattern = _min$
    xFilesFactor = 0
    aggregationMethod = min
    [max]
    pattern = _max$
    xFilesFactor = 0
    aggregationMethod = max

## Find the channel_id

The `channel_id` is the `id` of the channel in the volkszaehler table `entities`.
vzlogger uses the UUID of the channel. Use this query to find the `id`:

    SELECT id, uuid, type FROM entities WHERE uuid = '<uuid from vzlogger.conf>';

## A stable device name

The number of `/dev/ttyUSB0` can change after a USB disconnect. Use a udev rule with the
serial number of the IR head, for example in `/etc/udev/rules.d/99-ir-heads.rules`:

    SUBSYSTEM=="tty", ENV{ID_SERIAL_SHORT}=="0029", SYMLINK+="usb-ir-house"
    SUBSYSTEM=="tty", ENV{ID_SERIAL_SHORT}=="0038", SYMLINK+="usb-ir-pv"

## Tests

    make check                      # unit tests, no hardware, no database
    SML2MARIADB_IT_DEFAULTS_FILE=/path/it.cnf make check-db

The unit tests use telegrams recorded from two meters (EMH, 9600 baud) in `tests/data/`.
The integration test needs the table `data_sml_test` and a user, see `sql/users.sql`.

## Packages

    make pkg     # make rpm, make deb or make tcz, from /etc/os-release

The files for the packages are in `packaging/`.

## License

GPL-3.0, see [LICENSE](LICENSE). sml2mariadb uses libsml, which has the license GPL-3.0.
