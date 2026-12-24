#!/bin/bash
# Integration test for sml2mariadb (docs/spec.md, "Integration test").
# SML2MARIADB_IT_DEFAULTS_FILE: MariaDB option file with two groups (sql/users.sql):
#   [client]       host, port, database and the user sml2mariadb_check (SELECT, DELETE).
#                  The mysql client of this test uses it.
#   [sml2mariadb]  user and password of sml2mariadb_test. This user has the same grants
#                  as the production writer. Thus a missing grant gives a failure here.
set -u
F=${SML2MARIADB_IT_DEFAULTS_FILE:-}
if [ -z "$F" ]; then
	echo "SKIP: SML2MARIADB_IT_DEFAULTS_FILE is not set"
	exit 0
fi
BIN=./sml2mariadb
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
START=1700000000000
FRAMES=186
fail=0

sql() { mysql --defaults-file="$F" -N -B -e "$1"; }
ok() { echo "ok   $1"; }
bad() { echo "FAIL $1"; fail=1; }

cat > "$WORK/house.conf" <<CONF
device = /dev/null
defaults_file = $F
defaults_group = sml2mariadb
table = data_sml_test
flush_interval = 1
channel = 1-0:16.7.0 5
channel = 1-0:1.8.0 3
channel = 1-0:2.8.0 4
CONF

sql "DELETE FROM data_sml_test" || { echo "FAIL: no access to data_sml_test"; exit 1; }

# test 1: one row for each value
$BIN -c "$WORK/house.conf" -f tests/data/house.bin -t $START 2> "$WORK/log1"
rc=$?
n=$(sql "SELECT COUNT(*) FROM data_sml_test")
[ $rc -eq 0 ] && [ "$n" -eq $((FRAMES * 3)) ] && ok "test 1: $n rows" || bad "test 1: rc=$rc rows=$n"
v=$(sql "SELECT value FROM data_sml_test WHERE channel_id = 5 AND timestamp = $START")
[ "$v" = "664.9" ] && ok "test 1: first 16.7.0 = $v" || bad "test 1: first 16.7.0 = $v"
v=$(sql "SELECT MAX(timestamp) - MIN(timestamp) FROM data_sml_test")
[ "$v" -eq $((FRAMES - 1)) ] && ok "test 1: time stamps" || bad "test 1: time stamp range $v"

# test 2: the same file again, the same rows
$BIN -c "$WORK/house.conf" -f tests/data/house.bin -t $START 2> "$WORK/log2"
rc=$?
n=$(sql "SELECT COUNT(*) FROM data_sml_test")
[ $rc -eq 0 ] && [ "$n" -eq $((FRAMES * 3)) ] && ok "test 2: $n rows" || bad "test 2: rc=$rc rows=$n"

# test 3: wrong port, ERROR and exit code 1, no crash
sed -e 's/^port.*/port = 1/' "$F" > "$WORK/bad.cnf"
grep -q '^port' "$WORK/bad.cnf" || printf 'port = 1\n' >> "$WORK/bad.cnf"
sed -e "s|^defaults_file.*|defaults_file = $WORK/bad.cnf|" "$WORK/house.conf" > "$WORK/bad.conf"
$BIN -c "$WORK/bad.conf" -f tests/data/house.bin -t $((START + 1000000)) 2> "$WORK/log3"
rc=$?
if [ $rc -eq 1 ] && grep -q 'ERROR database: connect' "$WORK/log3" && \
   grep -q "ERROR stop: $((FRAMES * 3)) values not written" "$WORK/log3"; then
	ok "test 3: rc=1, values kept"
else
	bad "test 3: rc=$rc"; cat "$WORK/log3"
fi

sql "DELETE FROM data_sml_test"
exit $fail
