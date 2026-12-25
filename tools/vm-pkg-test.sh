#!/bin/bash
# vm-pkg-test.sh - copy this git tree into each VM and run tools/pkg-test.sh there.
# Usage: tools/vm-pkg-test.sh VM...     (VM: debian12, debian13, el9)
# Each run uses a new directory in the VM (src-<time>). The script removes nothing.
# Logs: $VM_DIR/logs/<vm>.log
set -u
VM_DIR=${VM_DIR:-/newtank/vm/sml2mariadb}
TOP=$(cd "$(dirname "$0")/.." && pwd)
RUN=src-$(date +%Y%m%d%H%M%S)
mkdir -p "$VM_DIR/logs"

for vm in "$@"; do
	(
		log=$VM_DIR/logs/$vm.log
		opt=
		[ "$vm" = el9 ] && opt=--system-libsml
		tar -C "$TOP" --exclude=./build --exclude='./packaging/*/out' -cf - . |
			"$TOP/tools/vm.sh" ssh "$vm" "mkdir $RUN && tar -C $RUN -xf -"
		"$TOP/tools/vm.sh" ssh "$vm" "cd $RUN && tools/pkg-test.sh $opt" > "$log" 2>&1
		echo "$vm rc=$?" >> "$log"
	) &
done
wait
for vm in "$@"; do
	echo "######## $vm"
	grep -E '^==|^ok |FAIL|rc=|checks|error|uid=|^drwx|^# |^version' "$VM_DIR/logs/$vm.log" |
		grep -v sml_octet_string | tail -14
done
