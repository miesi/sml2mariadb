#!/bin/bash
# vm.sh - test VMs for the package builds, with qemu-kvm only (no libvirt, no root).
#
# Usage: tools/vm.sh fetch|start|stop|ssh|status NAME [COMMAND...]
#   NAME: debian12, debian13, el9
#
# Why no libvirt: the default network of libvirt adds NAT rules and a dnsmasq on
# the host. The VMs use the user network of qemu (slirp). SSH goes to 127.0.0.1 only.
# The host network does not change.
#
# VM_DIR must have space for the images (about 1 GB each). /dev/kvm must be writable.
set -eu

VM_DIR=${VM_DIR:-/newtank/vm/sml2mariadb}
QEMU=${QEMU:-/usr/libexec/qemu-kvm}
MEM=${MEM:-2048}
CPUS=${CPUS:-2}

usage() { sed -n '2,10p' "$0"; exit 2; }
[ $# -ge 2 ] || usage
CMD=$1 NAME=$2
shift 2

# name -> image URL, checksum type, checksum, SSH port, user
case $NAME in
debian12)
	URL=https://cloud.debian.org/images/cloud/bookworm/latest/debian-12-genericcloud-amd64.qcow2
	SUMS=https://cloud.debian.org/images/cloud/bookworm/latest/SHA512SUMS
	PORT=2212 VUSER=debian ;;
debian13)
	URL=https://cloud.debian.org/images/cloud/trixie/latest/debian-13-genericcloud-amd64.qcow2
	SUMS=https://cloud.debian.org/images/cloud/trixie/latest/SHA512SUMS
	PORT=2213 VUSER=debian ;;
el9)
	URL=https://yum.oracle.com/templates/OracleLinux/OL9/u8/x86_64/OL9U8_x86_64-kvm-b293.qcow2
	# SHA256 from https://yum.oracle.com/oracle-linux-templates.html
	SHA256=${EL9_SHA256:-b12103391327abee8090686759c0d62dac9a7af2bf0f45fdf6b0d085a0fbb52b}
	SUMS=
	PORT=2209 VUSER=cloud-user ;;
*) usage ;;
esac

D=$VM_DIR/$NAME
BASE=$VM_DIR/images/$(basename "$URL")
KEY=$VM_DIR/id_ed25519
SSH="ssh -i $KEY -p $PORT -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=5 $VUSER@127.0.0.1"

fetch() {
	mkdir -p "$VM_DIR/images"
	[ -f "$KEY" ] || ssh-keygen -q -t ed25519 -N '' -C "vm.sh test key" -f "$KEY"
	if [ ! -f "$BASE" ]; then
		curl -fsSL -o "$BASE.tmp" "$URL"
		if [ -n "$SUMS" ]; then
			want=$(curl -fsSL "$SUMS" | awk -v f="$(basename "$URL")" '$2 == f {print $1}')
			got=$(sha512sum "$BASE.tmp" | cut -d' ' -f1)
		else
			want=$SHA256
			got=$(sha256sum "$BASE.tmp" | cut -d' ' -f1)
		fi
		if [ -z "$want" ] || [ "$want" != "$got" ]; then
			echo "checksum error for $URL: got $got, expected ${want:-nothing}" >&2
			echo "keep $BASE.tmp for a check" >&2
			exit 1
		fi
		mv "$BASE.tmp" "$BASE"
	fi
	echo "$BASE"
}

start() {
	[ -f "$BASE" ] || fetch >/dev/null
	mkdir -p "$D"
	if [ -f "$D/pid" ] && kill -0 "$(cat "$D/pid")" 2>/dev/null; then
		echo "$NAME runs already"; return
	fi
	if [ ! -f "$D/disk.qcow2" ]; then
		# No size: the overlay has the size of the image. A smaller size cuts the disk.
		qemu-img create -q -f qcow2 -F qcow2 -b "$BASE" "$D/disk.qcow2"
		printf 'instance-id: %s\nlocal-hostname: %s\n' "$NAME" "$NAME" > "$D/meta-data"
		cat > "$D/user-data" <<EOF
#cloud-config
users:
  - name: $VUSER
    sudo: ALL=(ALL) NOPASSWD:ALL
    shell: /bin/bash
    ssh_authorized_keys:
      - $(cat "$KEY.pub")
EOF
		genisoimage -quiet -output "$D/seed.iso" -volid cidata -joliet -rock \
			"$D/user-data" "$D/meta-data"
	fi
	"$QEMU" -machine q35,accel=kvm -cpu host -m "$MEM" -smp "$CPUS" \
		-drive file="$D/disk.qcow2",if=virtio \
		-drive file="$D/seed.iso",if=virtio,media=cdrom,readonly=on \
		-netdev user,id=n0,hostfwd=tcp:127.0.0.1:$PORT-:22 \
		-device virtio-net-pci,netdev=n0 \
		-display none -serial file:"$D/console.log" \
		-daemonize -pidfile "$D/pid"
	for _ in $(seq 1 60); do
		if $SSH true </dev/null 2>/dev/null; then echo "$NAME: ssh on 127.0.0.1:$PORT"; return; fi
		sleep 5
	done
	echo "$NAME: no ssh after 300 s, see $D/console.log" >&2
	exit 1
}

case $CMD in
fetch) fetch ;;
start) start ;;
stop)
	if [ -f "$D/pid" ]; then kill "$(cat "$D/pid")" 2>/dev/null || true; rm -f "$D/pid"; fi ;;
ssh) exec $SSH "$@" ;;
status)
	if [ -f "$D/pid" ] && kill -0 "$(cat "$D/pid")" 2>/dev/null; then echo "$NAME: runs, port $PORT"
	else echo "$NAME: stopped"; fi ;;
*) usage ;;
esac
