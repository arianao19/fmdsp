#!/bin/sh
set -eu

tmp1=$(mktemp "${TMPDIR:-/tmp}/fmdsp-cli.XXXXXX")
tmp2=$(mktemp "${TMPDIR:-/tmp}/fmdsp-cli.XXXXXX")
cleanup() {
    rm -f "$tmp1" "$tmp2"
}
trap cleanup EXIT

./fmdsp_cli --frames 64 --rate 48000 --freq 440 \
    --attack 8 --release 8 --release-at 32 --out "$tmp1"
./fmdsp_cli --frames 64 --rate 48000 --freq 440 \
    --attack 8 --release 8 --release-at 32 --out "$tmp2"
test "$(wc -c < "$tmp1")" -eq 128
cmp "$tmp1" "$tmp2"

# Released tail is silent: 48 bytes, all zero. od pads differently per OS
# ("0" or "000"), so compare values, not text.
set -- $(dd if="$tmp1" bs=1 skip=80 count=48 2>/dev/null | od -An -v -t u1)
test "$#" -eq 48
for byte in "$@"; do
    test "$byte" -eq 0
done

size=$(./fmdsp_cli --frames 16 --rate 8000 --freq 220 | wc -c | tr -d ' ')
test "$size" -eq 32

./fmdsp_cli --frames 4 --freq 65535 >/dev/null
if ./fmdsp_cli --frames 4 --freq 65536 >/dev/null 2>&1; then
    exit 1
fi
if ./fmdsp_cli --frames 0 2>/dev/null; then
    exit 1
else
    test "$?" -eq 2
fi
if ./fmdsp_cli --frames 8 --op 9:65536:1000 2>/dev/null; then
    exit 1
else
    test "$?" -eq 2
fi

# rc CODE ARGS...: fmdsp_cli ARGS must exit with CODE; output is dropped.
rc() {
    want=$1
    shift
    set +e
    ./fmdsp_cli "$@" >/dev/null 2>&1
    got=$?
    set -e
    if test "$got" -ne "$want"; then
        echo "expected exit $want, got $got: fmdsp_cli $*" >&2
        exit 1
    fi
}

# Every argument error is exit 2; help is 0.
rc 0 --help
rc 0 -h
rc 2
rc 2 --rate 48000
rc 2 --bogus
for option in --frames --rate --freq --attack --release --release-at --op --out; do
    rc 2 --frames 4 "$option"
done
for bad in '' x 1x -1 +1 4294967296 99999999999999999999999; do
    rc 2 --frames "$bad"
done
rc 2 --frames 4 --rate 7999
rc 2 --frames 4 --rate 192001
rc 0 --frames 4 --rate 8000
rc 0 --frames 4 --rate 192000
rc 2 --frames 4 --freq 0
rc 2 --frames 4 --attack 10000001
rc 2 --frames 4 --release 10000001
rc 0 --frames 4 --attack 10000000 --release 10000000
rc 2 --frames 4 --release-at 4294967296
for op in 6:65536:0 1 1: 1:65536 1:65536: 1::5 :1:1 x:1:1 1:2097153:0 \
    1:0:32768 1:0:0:0 1:000000000000000000000000000000001:0; do
    rc 2 --frames 4 --op "$op"
done
rc 0 --frames 4 --op 5:2097152:32767 --op 0:0:0

# --release-at at or past the end changes nothing; at 0 the note is silent.
./fmdsp_cli --frames 64 --attack 8 --out "$tmp1"
./fmdsp_cli --frames 64 --attack 8 --release 8 --release-at 64 --out "$tmp2"
cmp "$tmp1" "$tmp2"
./fmdsp_cli --frames 64 --attack 8 --release 8 --release-at 4294967295 --out "$tmp2"
cmp "$tmp1" "$tmp2"
./fmdsp_cli --frames 64 --release-at 0 --out "$tmp1"
set -- $(od -An -v -t u1 "$tmp1")
test "$#" -eq 128
for byte in "$@"; do
    test "$byte" -eq 0
done

# Output errors exit 1: unopenable path, closed stdout, full device.
rc 1 --frames 4 --out /nonexistent-dir/out.pcm
set +e
./fmdsp_cli --frames 4 >&- 2>/dev/null # fails at the final flush
code=$?
set -e
test "$code" -eq 1
for release in '' '--release-at 10'; do # fails mid-render, before/after release
    set +e
    ./fmdsp_cli --frames 100000 $release >&- 2>/dev/null
    code=$?
    set -e
    test "$code" -eq 1
done
if test -w /dev/full; then # Linux, FreeBSD: every write fails with ENOSPC
    rc 1 --frames 4 --out /dev/full
    set +e
    ./fmdsp_cli --frames 4 >/dev/full 2>/dev/null
    code=$?
    set -e
    test "$code" -eq 1
fi
