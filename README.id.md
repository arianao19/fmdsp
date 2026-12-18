# fmdsp

[English](README.md) | Bahasa Indonesia

Inti sintesis FM enam operator dalam C11 murni yang hanya memakai aritmetika integer. Input yang sama menghasilkan sampel yang sama di semua arsitektur. Tanpa dependensi, tanpa heap, tanpa floating point di jalur render. CLI kecil merender PCM mentah.

> **Status:** fase pertama. Belum ada MIDI, SysEx, atau backend perangkat audio; lihat [DESIGN.id.md](DESIGN.id.md).

## Build dan test

```sh
make test                      # unit test + test CLI
make test WERROR=-Werror       # warning dianggap error
make test STD=-std=c99         # kompiler lama (gcc < 4.7)
make test CC="cc -fsanitize=address,undefined -fno-sanitize-recover=all -g"
make clean
```

Kebutuhan: kompiler C99 atau lebih baru dan `make` (GNU atau BSD). Kompiler tanpa `<stdatomic.h>` (gcc 4.8) otomatis memakai fallback `volatile`; ini aman karena parameter live hanya memakai load dan store relaxed pada `int32_t` yang selaras.

## Pemakaian

```sh
make fmdsp_cli
./fmdsp_cli --frames 48000 --rate 48000 --freq 440 --attack 480 --release 4800 \
  --release-at 24000 --op 0:131072:12000 --out tone.pcm
# putar (PCM s16le mono):  ffplay -f s16le -ar 48000 -ac 1 tone.pcm
```

`--freq` 1 sampai 65535 Hz (batas Q16.16) dan `--rate` 8000 sampai 192000 Hz. Tanpa `--out`, sampel dikirim ke stdout.

Sebagai library, salin `fmdsp.h` dan `fmdsp.c` ke project kamu. API-nya (patch, parameter live, voice, `fmdsp_render`) dijelaskan di [DESIGN.id.md](DESIGN.id.md).

## Platform yang sudah diuji

`make test` dengan `-Werror`, C11 dan C99, pada 18 Desember 2026: macOS 27 arm64 (juga ASan + UBSan), Debian 12 aarch64 (juga ASan + UBSan), FreeBSD 15.1 amd64 (juga ASan + UBSan) dan i386, FreeBSD 13.0, OpenBSD 8.0, Mac OS X 10.6.8, Windows XP dengan Cygwin 2.5.2, userland FreeBSD 9.3 dan 10.4, Alpine 3.25 (aarch64, x86_64, s390x big-endian), Debian 7 dan 8, Ubuntu 14.04, CentOS 7, dan Debian 6 (hanya C99). `test_fmdsp` memeriksa checksum golden, jadi hasil yang berbeda di salah satunya membuat test gagal.

## Struktur

```
fmdsp.h, fmdsp.c   inti FM, envelope, parameter live
fmdsp_cli.c        CLI render PCM
test_fmdsp.c       unit test, termasuk checksum golden
test_cli.sh        test CLI
DESIGN.md          model, API, batasan, langkah berikutnya
```

## Kontribusi

Laporan bug dan patch dipersilakan. Sertakan `uname -a`, `cc --version`, dan output lengkap perintah yang gagal. Inti harus tetap integer saja dan tanpa alokasi, tambahkan test yang gagal tanpa perbaikanmu, dan jalankan perintah di bagian Build dan test sebelum mengirim patch.

## Lisensi

[0BSD](LICENSE): bebas dipakai, diubah, dan disebarkan untuk tujuan apa pun, tanpa syarat atribusi.
