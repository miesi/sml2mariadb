# sml2mariadb on piCore (Tiny Core Linux)

piCore runs from RAM. Thus the SD card gets almost no writes.
Changes in RAM are lost at a reboot, except the files in `/opt/.filetool.lst`.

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

Not tested on piCore.

The clock check (`clock_check = ntp`) needs an NTP client that sets the kernel status.
If sml2mariadb writes "system clock is not synchronized" all the time, set `clock_check = none`.
Then make sure that the clock is correct before the start.
