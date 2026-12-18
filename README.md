# fmdsp

fmdsp generates six-operator FM synthesis audio using integer arithmetic only; rendering allocates no memory and uses no floating point. `test_fmdsp` compares two 256-frame renders (48 kHz, 440 Hz) against a fixed checksum, and that check passes on every platform listed under Tested platforms. `fmdsp_cli` writes raw 16-bit PCM.

> Status: first phase. There is no MIDI, SysEx or audio device backend yet; see [DESIGN.md](DESIGN.md#first-phase-limits).

## Build and test

```sh
make test                      # unit tests + CLI tests
make test WERROR=-Werror       # warnings are errors
make test STD=-std=c99         # old compilers (gcc < 4.7)
make test CC="cc -fsanitize=address,undefined -fno-sanitize-recover=all -g"
make clean
```

Requirements: a C99 or newer compiler and `make` (GNU or BSD). Compilers without `<stdatomic.h>` (gcc 4.8) get a `volatile` fallback automatically, which is safe because live parameters use only relaxed loads and stores of aligned `int32_t`.

## Usage

```sh
make fmdsp_cli
./fmdsp_cli --frames 48000 --rate 48000 --freq 440 --attack 480 --release 4800 \
  --release-at 24000 --op 0:131072:12000 --out tone.pcm
# play (PCM s16le mono):  ffplay -f s16le -ar 48000 -ac 1 tone.pcm
```

`--freq` is 1 to 65535 Hz (Q16.16 limit) and `--rate` 8000 to 192000 Hz. Without `--out` the samples go to stdout.

As a library, copy `fmdsp.h` and `fmdsp.c` into your project. The API (patch, live parameters, voice, `fmdsp_render`) is described in [DESIGN.md](DESIGN.md#core-api).

## Tested platforms

`make test` with `-Werror`, C11 and C99, on 18 December 2026: macOS 27 arm64 (also ASan + UBSan), Debian 12 aarch64 (also ASan + UBSan), FreeBSD 15.1 amd64 (also ASan + UBSan) and i386, FreeBSD 13.0, OpenBSD 8.0, Mac OS X 10.6.8, Windows XP with Cygwin 2.5.2, FreeBSD 9.3 and 10.4 userlands, Alpine 3.25 (aarch64, x86_64, s390x big-endian), Debian 7 and 8, Ubuntu 14.04, CentOS 7, and Debian 6 (C99 only). `test_fmdsp` checks a golden checksum, so a different result on any of them fails the test. The CLI output checks added that day (`test_cli.sh`) have run since on macOS 27, Debian 12 aarch64 and FreeBSD 15.1 only. Native Windows (mingw-w64, UCRT, GitHub Actions `windows-latest`), C11 and C99, from 19 December 2026; `test_cli.sh` skips three POSIX-only output checks there and says so.

## Layout

```
fmdsp.h, fmdsp.c   FM core, envelope, live parameters
fmdsp_cli.c        PCM render CLI
test_fmdsp.c       unit tests, including the golden checksum
test_cli.sh        CLI tests
DESIGN.md          model, API, limits, next steps
```

## Contributing

Bug reports and patches are welcome. Include `uname -a`, `cc --version` and the full output of the failing command. Keep the core integer-only and allocation-free, add a test that fails without your fix, and run the commands under Build and test first.

## License

[ISC](LICENSE): free to use, modify and distribute for any purpose, as long as the copyright notice and the license text stay with the copies.
