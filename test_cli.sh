#!/bin/sh
set -eu

tmp1=$(mktemp "${TMPDIR:-/tmp}/fmdsp-cli.XXXXXX")
tmp2=$(mktemp "${TMPDIR:-/tmp}/fmdsp-cli.XXXXXX")
tmp3=$(mktemp "${TMPDIR:-/tmp}/fmdsp-cli.XXXXXX")
cleanup() {
    rm -f "$tmp1" "$tmp2" "$tmp3"
}
trap cleanup EXIT

# Messages start with argv[0]. Windows passes the program's own path there,
# possibly with .exe; elsewhere it is exactly what the script ran.
case $(uname -s) in
MINGW* | MSYS* | CYGWIN*) prog='*fmdsp_cli*' windows=1 ;;
*) prog='./fmdsp_cli' windows= ;;
esac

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

# Golden PCM (POSIX cksum): defaults, an envelope with release, another rate
# and pitch. 513 and 600 frames cross block joins and leave a 1-frame tail.
golden() {
    want=$1
    shift
    set -- $(./fmdsp_cli "$@" | cksum)
    test "$1" = "$want"
}
golden 2185539890 --frames 513
golden 1846232 --frames 600 --attack 100 --release-at 300 --op 0:131072:12000
golden 1562880968 --frames 600 --rate 8000 --freq 1000 --release 200 \
    --release-at 300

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
    ./fmdsp_cli "$@" >/dev/null 2>"$tmp3"
    got=$?
    set -e
    if test "$got" -ne "$want"; then
        echo "expected exit $want, got $got: fmdsp_cli $*" >&2
        exit 1
    fi
    # Help and argument errors print usage; success prints nothing.
    err=$(cat "$tmp3")
    case $want:${1-} in
    0:--help | 0:-h | 2:*)
        case $err in
        "usage: "$prog" --frames N "*) ;;
        *) echo "no usage: fmdsp_cli $*" >&2; exit 1 ;;
        esac ;;
    0:*)
        test -z "$err" ;;
    esac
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
for option in --rate --freq --attack --release --release-at; do
    rc 2 --frames 4 "$option" ''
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
    1:0:32768 1:0:0:0 1:000000000000000000000000000000001:0 \
    1:00000000000000000000000000000001:0; do
    rc 2 --frames 4 --op "$op"
done
rc 0 --frames 4 --op 5:2097152:32767 --op 0:0:0
rc 0 --frames 4 --op 1:0000000000000000000000000000001:0 # 31 digits fit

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
case $(cat "$tmp3") in fopen:*) ;; *) exit 1 ;; esac
if test "$windows"; then
    # A native Windows program gets no "closed" fd 1 from the shell, ulimit
    # does not reach it, and /dev/full exists only inside MSYS2.
    echo "test_cli.sh: skipped on Windows: closed stdout, ulimit -f, /dev/full" >&2
    exit 0
fi
set +e
./fmdsp_cli --frames 4 >&- 2>"$tmp3" # fails at the final flush
code=$?
set -e
test "$code" -eq 1
case $(cat "$tmp3") in $prog": cannot write output") ;; *) exit 1 ;; esac
# A file that may not grow: the error appears only when --out is closed.
if (ulimit -f 0) 2>/dev/null; then
    set +e
    (ulimit -f 0; trap '' XFSZ; exec ./fmdsp_cli --frames 4 --out "$tmp1") 2>/dev/null
    code=$?
    set -e
    test "$code" -eq 1
fi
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
