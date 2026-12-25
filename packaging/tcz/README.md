# sml2mariadb on piCore (Tiny Core Linux)

piCore operates from RAM. Thus the SD card gets almost no writes.
A reboot removes all changes in RAM. Only the files in `/opt/.filetool.lst` stay (`filetool.sh -b`).

## Build the extension (on piCore)

    tce-load -wi compiletc mariadb-dev squashfs-tools git curl
    git clone https://github.com/miesi/sml2mariadb.git
    cd sml2mariadb
    make tcz

The result is in `packaging/tcz/out/`: `sml2mariadb.tcz` with `.dep`, `.md5.txt`, `.list` and `.info`.

## Install

    cp packaging/tcz/out/sml2mariadb.tcz* /etc/sysconfig/tcedir/optional/
    echo sml2mariadb.tcz >> /etc/sysconfig/tcedir/onboot.lst
    tce-load -i sml2mariadb

## Configure

    sudo mkdir -p /usr/local/etc/sml2mariadb
    sudo cp /usr/local/share/doc/sml2mariadb/example.conf /usr/local/etc/sml2mariadb/house.conf
    sudo cp /usr/local/share/doc/sml2mariadb/my.cnf.example /usr/local/etc/sml2mariadb/my.cnf

Set `defaults_file = /usr/local/etc/sml2mariadb/my.cnf` in `house.conf`.
Then keep the configuration and start the service at boot:

    echo usr/local/etc/sml2mariadb >> /opt/.filetool.lst
    echo /usr/local/etc/init.d/sml2mariadb start >> /opt/bootlocal.sh
    filetool.sh -b

## Log

The log goes to the syslog ring buffer in RAM:

    logread | grep sml2mariadb

## Status

Tested on piCore 17.0.1 on a Raspberry Pi Model B Rev 2 (2026-12-25): boot, two IR heads,
USB disconnect, reboot, `make tcz` on the Pi (gcc 15.2, ARMv6, 163 unit test checks).
The extension needs `openssl-1.1.1.tcz` (the MariaDB client of piCore 17 uses OpenSSL 1.1).

## Clock

busybox `ntpd` sets the kernel status UNSYNC again and again. Thus `clock_check = ntp`
does not work on piCore: sml2mariadb does not keep most values. Use `clock_check = none`.
Then start sml2mariadb only after the first NTP answer, for example in `/opt/bootlocal.sh`:

    until timeout 30 ntpd -q -n -p pool.ntp.org; do sleep 10; done
    ntpd -p pool.ntp.org
    /usr/local/etc/init.d/sml2mariadb start

`tools/picore-image.sh` makes an SD card image with these settings.
