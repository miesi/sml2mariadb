# sml2mariadb - specification

## Why

An electricity meter with an optical (IR) interface sends SML telegrams.
A small computer (for example a Raspberry Pi) reads these telegrams with an IR head on USB.
Today, vzlogger reads the telegrams and sends the values with HTTP to the volkszaehler middleware (PHP).
The middleware writes the values into the MariaDB table `data`.

This chain has these problems:

- It has many parts (vzlogger, Apache, PHP, ppm middleware) on a computer with 512 MB RAM.
- vzlogger stopped to read one meter for 4 months and did not show an error (2026-08-11).
- vzlogger stopped with SIGSEGV (2026-12-01).
- The USB IR head disconnects again and again. The reader must open the device again without help.

sml2mariadb replaces the chain with one small program in C.
It reads SML from a serial device and writes the values directly into the MariaDB table `data`.
The table, the consolidation (`energy_5m`) and the Grafana dashboard stay the same.

## What

### Steps

| Step | Output | Status |
|---|---|---|
| 1 | MariaDB table `data` (volkszaehler schema) | this specification |
| 2 | Carbon plaintext protocol (go-carbon) | this specification |
| 3 | HTTP `/metrics` for Prometheus | subsequent work |

### Targets

| Target | Architecture | Package |
|---|---|---|
| Raspbian 11 (current Pi) | armhf (ARMv6) | binary, built on the Pi |
| Enterprise Linux 8 and 9 | x86_64 | RPM (`make rpm`) |
| Debian 12 and 13 | amd64 | DEB (`make deb`) |
| piCore (Tiny Core Linux) 17 | armhf (ARMv6) | TCZ (`make tcz`) |

`make pkg` finds the target from `/etc/os-release` and starts `make rpm`, `make deb` or `make tcz`.

### Dependencies

- libsml 1.1.5 or newer (GPL-3.0). It decodes the SML file.
- MariaDB Connector/C (`libmariadb`). It writes to the database.
- No other library. The program does not use C++, JSON or CMake.

The license of sml2mariadb is GPL-3.0, because it uses libsml.

## How

### One process for each meter

One process reads one serial device.
A systemd template unit starts one process for each configuration file:

    sml2mariadb@house.service  ->  /etc/sml2mariadb/house.conf
    sml2mariadb@pv.service     ->  /etc/sml2mariadb/pv.conf

A failure of one meter has no effect on the other meter.

### Configuration file

The format is one `key = value` pair on each line.
A line that starts with `#` is a comment. Empty lines are permitted.

| Key | Default | Meaning |
|---|---|---|
| `device` | (mandatory) | serial device, for example `/dev/usb-ir-house` |
| `baud` | `9600` | serial speed. Permitted values: 2400, 4800, 9600, 19200, 38400, 57600, 115200 |
| `defaults_file` | (empty = no database) | MariaDB option file with host, port, user, password and database. See "Outputs" in step 2 |
| `defaults_group` | `sml2mariadb` | group in the option file |
| `table` | `data` | target table. Permitted characters: `A-Z a-z 0-9 _` |
| `channel` | (one or more) | `<OBIS> <channel_id>`, for example `1-0:16.7.0 5` |
| `flush_interval` | `10` | seconds between two writes to the database (1-3600) |
| `read_timeout` | `30` | seconds without a correct telegram. Then the program opens the device again (5-3600) |
| `buffer_max` | `100000` | maximum number of values in RAM (100-10000000) |
| `clock_check` | `ntp` | `ntp`: keep values only when the kernel clock is synchronized. `none`: no check (for a system where the NTP client does not set the kernel status) |

The program stops with exit code 2 when the configuration has an error.
The error message gives the line number.

The OBIS identifier has the format `A-B:C.D.E`. The program compares the first 5 bytes of the
SML object name. It ignores byte F (for example `*255`).
An OBIS identifier can occur only one time in the file.
The program ignores values for OBIS identifiers that are not in the file.

### Command line

    sml2mariadb -c FILE [-n] [-f INPUT [-t MS]] [-v]

| Option | Meaning |
|---|---|
| `-c FILE` | configuration file |
| `-n` | dry run. Do not connect to the database. Write each value to stdout |
| `-f INPUT` | read from a file and not from the device. At the end of the file, write the buffer and stop |
| `-t MS` | with `-f` only: the time stamp of the first frame in milliseconds. For tests |
| `-v` | write more log messages |

Log messages go to stderr (journald). Each message has a level: `ERROR`, `WARN`, `INFO` or `DEBUG`.

### Read a telegram (frame)

An SML transport frame (SML version 1) has this format:

    1b1b1b1b 01010101 <payload> 1b1b1b1b 1a <pad> <crc hi> <crc lo>

The program does not use `sml_transport_listen()` from libsml, because:

- It has no timeout. A device that sends no data stops the program for all time.
- It does not examine the CRC.
- It does not remove the escape sequence (`1b1b1b1b 1b1b1b1b` in the payload means `1b1b1b1b`).

The frame parser of sml2mariadb does these steps:

1. Find the start sequence `1b1b1b1b 01010101`. Ignore all bytes before it.
2. Read the frame in blocks of 4 bytes.
3. If a block is `1b1b1b1b` and the subsequent block is also `1b1b1b1b`, then add one `1b1b1b1b` to the payload.
4. If a block is `1b1b1b1b` and the subsequent block starts with `1a`, then the frame is complete.
5. Calculate CRC16 (`sml_crc16_calculate()`) for all bytes of the frame, but not the last 2 bytes. Compare it with the last 2 bytes (high byte first).
6. Remove `<pad>` bytes (0-3) from the end of the payload.
7. If the frame is longer than 8192 bytes, or another escape sequence occurs, then ignore the frame and go to step 1.

The parser keeps its state between two calls. Data can come in pieces of all sizes.

### Decode the values

1. Give the payload to `sml_file_parse()`.
2. Use each message of type `SML_MESSAGE_GET_LIST_RESPONSE`.
3. For each entry with an integer value: value = `sml_value_to_double()` * 10^scaler. For a negative scaler, divide by 10^-scaler. Thus 6649 with scaler -1 gives exactly the double 664.9.
4. Ignore entries with no value, with an octet string or with a boolean.
5. Find the `channel_id` for the OBIS identifier. If there is no `channel_id`, ignore the entry.

The value has the unit that the meter sends (W for 16.7.0, Wh for 1.8.0, 2.8.0 and 2.8.1).
The program does not change the sign. Example: the PV meter sends a negative 16.7.0 for production.

### Time stamp

- The time stamp is the system time (CLOCK_REALTIME) in milliseconds when the frame is complete.
- With `-f`, the program reads the file very fast. Thus frame n gets the time stamp start + n milliseconds.
  The start is the value of `-t`, or the system time. The program does not examine the clock.
- All values of one frame get the same time stamp.
- If `clock_check = ntp` and the system clock is not synchronized (`ntp_adjtime()` gives `TIME_ERROR`), then the program does not keep the values.
  It writes one `WARN` message when this starts and one `INFO` message when this stops.

- The program never keeps a value with a time stamp before the build time of the program
  (`SML2MARIADB_BUILD_EPOCH`, from `SOURCE_DATE_EPOCH` or the time of `make`).
  This check is always on, also with `clock_check = none`, but not with `-f`.
  It writes one `WARN` message when this starts and one `INFO` message when this stops.

Reason: a Raspberry Pi has no real-time clock. After a power failure, the time is wrong until NTP is synchronized.
Without NTP, the clock starts at 1970-01-01. The build time check stops these time stamps also when the
NTP client does not set the kernel status (busybox ntpd).

### Buffer

- The buffer is a ring buffer in RAM for `buffer_max` values. Each value has `channel_id`, time stamp and value.
- If the buffer is full, then the program removes the oldest value. It writes one `WARN` message for each flush interval with the number of lost values.
- Values in the buffer are lost when the program stops without a flush or when the computer has a power failure.

### Write to the database

Each `flush_interval` seconds the program does these steps:

1. If there is no connection, then connect with the option file (`MYSQL_READ_DEFAULT_FILE`, `MYSQL_READ_DEFAULT_GROUP`).
   Set connect, read and write timeouts to 10 seconds.
2. Prepare this statement one time for each connection:

        INSERT INTO `<table>` (`timestamp`, `channel_id`, `value`) VALUES (?, ?, ?)
        ON DUPLICATE KEY UPDATE `value` = VALUES(`value`)

3. Start a transaction. Execute the statement for a maximum of 1000 values from the start of the buffer.
4. Commit. Then remove these values from the buffer. Do steps 3 and 4 again until the buffer is empty.
5. If an error occurs, then roll back, close the connection and keep the values in the buffer.
   The program tries again at the next flush. The time between two tries increases to a maximum of 60 seconds.

`ON DUPLICATE KEY UPDATE` makes a write idempotent. If a commit is successful but the program does not get the result, then the next try writes the same rows again without an error.

### Open the device again

The program closes the device and opens it again after 5 seconds when:

- `read()` gives an error or end of file,
- `poll()` gives `POLLERR`, `POLLHUP` or `POLLNVAL`,
- no correct frame came for `read_timeout` seconds.

It writes one `WARN` message when the device is lost and one `INFO` message when the first correct frame comes again.
The program does not stop when the device is missing. It tries again each 5 seconds.

### Stop

On SIGTERM or SIGINT, the program does a last flush (maximum 10 seconds) and stops with exit code 0.

### Database user

    CREATE USER 'sml2mariadb'@'<pi ip>' IDENTIFIED BY '...';
    GRANT SELECT (`value`), INSERT, UPDATE ON volkszaehler.data TO 'sml2mariadb'@'<pi ip>';

`UPDATE` and `SELECT (value)` are necessary for `ON DUPLICATE KEY UPDATE value = VALUES(value)`.
Without `SELECT (value)`, MariaDB refuses the prepared statement.

## Step 2: Carbon

The program can also send each value to a Carbon receiver (for example go-carbon) with the plaintext protocol.

### Configuration

| Key | Default | Meaning |
|---|---|---|
| `carbon_host` | (empty = off) | host name or IP address of the Carbon receiver |
| `carbon_port` | `2003` | TCP port |
| `carbon_prefix` | (mandatory with `carbon_host`) | first part of the metric path, for example `home.meter.house` |
| `carbon_names` | `name` | `name`: use the name of the channel. `obis`: use the OBIS identifier |
| `carbon_interval` | `0` | `0`: send each value. 1-3600: send average, minimum and maximum for each interval of this number of seconds |

The `channel` line gets an optional third field, the name:

    channel = 1-0:16.7.0 5 power_w
    channel = 1-0:2.8.1 - production_wh

Permitted characters in the name: `A-Z a-z 0-9 _`, maximum 31 characters.
The `channel_id` `-` means: do not write this value to the database.

### Outputs

- The program needs at least one output: `defaults_file` (database) or `carbon_host` (Carbon).
  Without an output, the program stops with exit code 2. The dry run (`-n`) needs no output.
- With `carbon_host`, `carbon_prefix` is mandatory. Permitted characters: `A-Z a-z 0-9 _ . -`.

### Metric path

| `carbon_names` | Name in the `channel` line | Path |
|---|---|---|
| `name` | `power_w` | `home.meter.house.power_w` |
| `name` | (no name) | `home.meter.house.obis_1_0_16_7_0` |
| `obis` | (all) | `home.meter.house.obis_1_0_16_7_0` |

### Interval (minimum and maximum)

A whisper file has only one aggregation method. Thus the minimum and the maximum need their own metrics.
With `carbon_interval = N`, the program does these steps for each channel:

1. It puts each value into the bucket of N seconds that contains its time stamp.
   The buckets start at multiples of N seconds since 1970-01-01 00:00 UTC.
2. When a value of a later bucket comes, or when the flush time is at or after the end of the bucket,
   the program sends 3 lines for the bucket. The time stamp is the start of the bucket:

| Path | Value |
|---|---|
| `<path>` | average of the values in the bucket |
| `<path>_min` | minimum |
| `<path>_max` | maximum |

3. At the stop, the program sends all buckets that are not empty.

The suffixes agree with the usual storage-aggregation rules of go-carbon (`_min$` = min, `_max$` = max).
The first retention of the storage schema must be N seconds, for example
`retentions = 10s:14d,1m:180d,5m:2y,1h:10y` for `carbon_interval = 10`.

### Send

- One line for each value: `<path> <value> <time stamp in seconds>`. The value has the format `%.15g`.
- Each `flush_interval` seconds the program sends a maximum of 1000 lines in one block, until the buffer is empty.
- The connection stays open. Connect, send and receive have a timeout of 10 seconds.
- The program sends from a second ring buffer, independent of the database. A failure of one output has no effect on the other output.
- If the connection fails, then the program tries again with the same backoff as for the database.
- Carbon has no acknowledgement. Values in the TCP send buffer can be lost when the receiver stops.
  Values that the program sends again after an error can arrive two times. Carbon keeps the last value.

## Tests

### Unit tests (`make check`, no hardware, no database)

1. Configuration: a correct file gives all values. Defaults are correct.
2. Configuration: each of these errors gives a message with the line number: no `device`, a bad OBIS, a bad `channel_id`, a duplicate OBIS, an unknown key, a value out of range.
3. OBIS: `1-0:16.7.0` gives the bytes 1, 0, 16, 7, 0. Byte F has no effect on the comparison.
4. Frame parser: the recorded file of each meter gives the correct number of frames and no CRC error.
5. Frame parser: the same file in pieces of 1 byte, 3 bytes and 1000 bytes gives the same frames.
6. Frame parser: random bytes before a frame have no effect.
7. Frame parser: a frame with one changed byte gives a CRC error and no frame. The subsequent frame is correct.
8. Frame parser: an escaped `1b1b1b1b` in the payload is decoded correctly (frame made by the test, with a correct CRC).
9. Frame parser: a frame longer than 8192 bytes is ignored.
10. Decoder: the first frame of the house meter gives 16.7.0, 1.8.0 and 2.8.0 with the correct values and scaler.
11. Decoder: OBIS identifiers that are not configured give no values.
12. Buffer: push and pop in the correct sequence. A full buffer removes the oldest value and counts it.
13. Time check: a time stamp before the build time is not plausible. The build time and later are plausible.
14. Configuration: the third field of `channel` gives the name. `-` as `channel_id` gives no database channel.
    These give an error: a bad name, `carbon_host` without `carbon_prefix`, a bad `carbon_names`, no output.
15. Carbon path: `name` mode with and without a name, and `obis` mode, give the paths in the table above.
16. Carbon send: a local TCP server receives the correct lines. The buffer is empty after the send.
17. Carbon send: no server on the port gives an error. The values stay in the buffer.
18. Interval: 3 values in one bucket and one value in the next bucket give average, minimum and maximum
    of the first bucket with the start of the bucket as time stamp. Two channels do not mix.
19. Interval: a flush before the end of the bucket sends nothing. A flush at the end sends the bucket.
    An empty bucket sends nothing.
20. Carbon line: the suffixes `_min` and `_max`. `carbon_interval` out of range gives an error.

### Integration test (`make check-db`, with database)

The test runs only when the environment variable `SML2MARIADB_IT_DEFAULTS_FILE` is set.
It uses the table `data_sml_test` (same structure as `data`).
The writer user of the test has the same grants as the production user (`sql/users.sql`).
A second user reads and deletes the test rows.

1. Read the recorded file of the house meter with `-f`. The table has one row for each value.
2. Read the same file again with the same `-t`. The number of rows is the same and there is no error.
3. A wrong port in the option file: the program writes `ERROR`, keeps the values and gives exit code 1 at the end of the file.

### Test on the Raspberry Pi

1. Dry run (`-n`) on both devices for 60 seconds. The values agree with the values of vzlogger.
2. Remove the IR head from USB and connect it again. The program reads again in less than 40 seconds.

## Definition of done (step 1)

- [x] `make check` passes on EL8 (ds10), Raspbian 11 (Pi) and macOS.
- [x] `make check-db` passes on ds10.
- [x] sml2mariadb@house and sml2mariadb@pv run on the Pi. vzlogger is stopped.
- [ ] Apache and the middleware are stopped.
- [ ] `energy_5m` has 288 buckets for one full day after the change.
- [x] README tells how to build, configure and start the program.
