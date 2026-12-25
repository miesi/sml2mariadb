#!/bin/bash
# picore-image.sh CONF - make an SD card image with piCore and sml2mariadb.
#
# The image starts with a static IP address, one user with an SSH key and sudo,
# the IR head driver (usb-serial), udev names for the IR heads and sml2mariadb.
# Run it as root on Linux (losetup, mount, sfdisk, resize2fs, mksquashfs).
# See tools/picore-image.conf.example for the variables in CONF.
# The script removes nothing. It writes OUT, OUT.gz and the work directory OUT.work.
set -euo pipefail

[ $# -eq 1 ] || { sed -n '2,8p' "$0"; exit 2; }
# shellcheck disable=SC1090
. "$1"
REPO=$(cd "$(dirname "$0")/.." && pwd)
WORK=$OUT.work
LOOP=

cleanup() {
	set +e
	mountpoint -q "$WORK/p1" && umount "$WORK/p1"
	mountpoint -q "$WORK/p2" && umount "$WORK/p2"
	[ -n "$LOOP" ] && losetup -d "$LOOP"
}
trap cleanup EXIT

[ ! -e "$WORK" ] || { echo "$WORK exists, use a new OUT name" >&2; exit 1; }
mkdir -p "$WORK/p1" "$WORK/p2" "$WORK/tcz" "$WORK/mydata"

echo "== image: $OUT ($SIZE)"
cp --sparse=always "$PICORE_IMG" "$OUT"
truncate -s "$SIZE" "$OUT"
# grow partition 2 (tce, ext4) to the end of the image
echo ', +' | sfdisk -q -N 2 "$OUT"
LOOP=$(losetup -P -f --show "$OUT")
e2fsck -f -y "${LOOP}p2" >/dev/null || [ $? -le 1 ]
resize2fs -p "${LOOP}p2" >/dev/null
mount "${LOOP}p1" "$WORK/p1"
mount "${LOOP}p2" "$WORK/p2"
TCE=$WORK/p2/tce

echo "== boot codes: nodhcp host=$HOST_NAME"
# cmdline.txt is one line
sed -i "1 s/\$/ nodhcp host=$HOST_NAME/" "$WORK/p1/cmdline.txt"
cat "$WORK/p1/cmdline.txt"

echo "== sml2mariadb.tcz"
S=$WORK/tcz
install -D -m 0755 "$SML_BIN" "$S/usr/local/sbin/sml2mariadb"
install -D -m 0755 "$REPO/packaging/tcz/sml2mariadb-run" "$S/usr/local/sbin/sml2mariadb-run"
install -D -m 0755 "$REPO/packaging/tcz/sml2mariadb.init" "$S/usr/local/etc/init.d/sml2mariadb"
for f in etc/example.conf etc/my.cnf.example README.md LICENSE; do
	install -D -m 0644 "$REPO/$f" "$S/usr/local/share/doc/sml2mariadb/$(basename "$f")"
done
mksquashfs "$S" "$TCE/optional/sml2mariadb.tcz" -noappend -all-root -no-progress >/dev/null
(cd "$TCE/optional" && md5sum sml2mariadb.tcz > sml2mariadb.tcz.md5.txt)

echo "== extensions"
for f in $EXTRA_TCZ; do
	cp "$f" "$f.md5.txt" "$TCE/optional/"
done
for name in $(for f in $EXTRA_TCZ; do basename "$f"; done) sml2mariadb.tcz; do
	grep -qx "$name" "$TCE/onboot.lst" || echo "$name" >> "$TCE/onboot.lst"
done
cat "$TCE/onboot.lst"

echo "== mydata.tgz"
M=$WORK/mydata
tar -C "$M" --numeric-owner -xzpf "$TCE/mydata.tgz"
TC_GID=$(awk -F: '$1 == "staff" {print $3}' "$M/etc/group")
grep -q "^$USER_NAME:" "$M/etc/passwd" || {
	echo "$USER_NAME:x:$USER_UID:$TC_GID:$USER_NAME:/home/$USER_NAME:/bin/sh" >> "$M/etc/passwd"
	# "*": no password login. SSH key login works.
	echo "$USER_NAME:*:20447:0:99999:7:::" >> "$M/etc/shadow"
}
install -d -m 0700 -o "$USER_UID" -g "$TC_GID" "$M/home/$USER_NAME" "$M/home/$USER_NAME/.ssh"
install -m 0600 -o "$USER_UID" -g "$TC_GID" "$AUTHORIZED_KEYS" "$M/home/$USER_NAME/.ssh/authorized_keys"

install -d -m 0755 "$M/usr/local/etc/ssh"
if [ -n "${HOST_KEYS_DIR:-}" ]; then
	for t in rsa ecdsa ed25519; do
		install -m 0600 -o 0 -g 0 "$HOST_KEYS_DIR/ssh_host_${t}_key" "$M/usr/local/etc/ssh/"
		install -m 0644 -o 0 -g 0 "$HOST_KEYS_DIR/ssh_host_${t}_key.pub" "$M/usr/local/etc/ssh/"
	done
fi
cat > "$M/usr/local/etc/ssh/sshd_config" <<EOF
# sshd_config from tools/picore-image.sh: SSH keys only
PermitRootLogin no
PasswordAuthentication no
KbdInteractiveAuthentication no
MaxAuthTries 8
AuthorizedKeysFile .ssh/authorized_keys
Subsystem sftp /usr/local/lib/openssh/sftp-server
EOF

install -d -m 0700 -o 0 -g 0 "$M/usr/local/etc/sml2mariadb"
for f in "$SML_CONF_DIR"/*; do
	install -m 0600 -o 0 -g 0 "$f" "$M/usr/local/etc/sml2mariadb/"
done
sed -i 's|^defaults_file *=.*|defaults_file = /usr/local/etc/sml2mariadb/my.cnf|' \
	"$M"/usr/local/etc/sml2mariadb/*.conf
# busybox ntpd sets the kernel status UNSYNC again and again (tested on piCore 17).
# bootlocal.sh waits for the first NTP answer before sml2mariadb starts.
for f in "$M"/usr/local/etc/sml2mariadb/*.conf; do
	grep -q '^clock_check' "$f" || printf '# busybox ntpd: see bootlocal.sh\nclock_check = none\n' >> "$f"
done

if [ -n "${UDEV_RULES:-}" ]; then
	install -D -m 0644 -o 0 -g 0 "$UDEV_RULES" "$M/etc/udev/rules.d/99-ir-heads.rules"
fi

for p in usr/local/etc/sml2mariadb usr/local/etc/ssh/sshd_config etc/udev/rules.d/99-ir-heads.rules; do
	grep -qx "$p" "$M/opt/.filetool.lst" || echo "$p" >> "$M/opt/.filetool.lst"
done

grep -q 'picore-image.sh' "$M/opt/bootlocal.sh" || cat >> "$M/opt/bootlocal.sh" <<EOF

# ------ from tools/picore-image.sh (sml2mariadb)
# static network (boot code nodhcp). Wait for the USB ethernet of the Pi.
for i in \$(seq 1 30); do [ -e /sys/class/net/eth0 ] && break; sleep 1; done
ifconfig eth0 $IP_ADDRESS netmask $NETMASK up
route add default gw $GATEWAY
echo "nameserver $DNS" > /etc/resolv.conf
grep -q "^$USER_NAME " /etc/sudoers || echo "$USER_NAME ALL=(ALL) NOPASSWD: ALL" >> /etc/sudoers
# no real-time clock: wait until the clock is set one time, then keep it synchronized.
# sml2mariadb starts after this loop. Thus it does not write time stamps from 1970.
until timeout 30 ntpd -q -n -p $NTP_SERVER; do sleep 10; done
ntpd -p $NTP_SERVER
# IR heads: driver and udev names (/dev/usb-ir-*)
udevadm control --reload
modprobe cp210x
udevadm trigger --action=add --subsystem-match=tty
udevadm settle --timeout=10
/usr/local/etc/init.d/sml2mariadb start
EOF

tops=$(cd "$M" && ls -A)
# shellcheck disable=SC2086
tar -C "$M" --numeric-owner -czpf "$TCE/mydata.tgz" $tops
tar -tzvf "$TCE/mydata.tgz" | grep -E "home/$USER_NAME|sml2mariadb|ssh_host_ed25519_key$|sshd_config|rules" || true

sync
cleanup
LOOP=
trap - EXIT
gzip -c "$OUT" > "$OUT.gz"
sha256sum "$OUT.gz" | tee "$OUT.gz.sha256"
echo "== done: $OUT.gz"
