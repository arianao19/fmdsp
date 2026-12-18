# Changelog

All notable changes are listed here. Dates are UTC. Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## Unreleased

### Changed

- License is now ISC: the copyright notice must stay with copies. 0.1.0 remains under 0BSD.

### Fixed

- `fmdsp_cli` on Windows: PCM written to stdout went through text mode, so each 0x0a byte became 0x0d 0x0a. stdout is now binary there, as `--out` already was.

- `fmdsp_cli` prints an error when the output cannot be written.

## [0.1.0] - 2026-12-18

First public release.

- Integer-only six-operator FM core: three modulator to carrier pairs, Q16.16 ratios, Q15 levels, quarter-wave sine table with integer interpolation.
- Per-voice linear attack/release envelope.
- Live parameters published through relaxed atomics (with a `volatile` fallback for compilers without `<stdatomic.h>`).
- `fmdsp_cli` renders s16le mono PCM to a file or stdout.
- Tests: patch validation, golden checksum, modulation, envelope, live updates, CLI determinism and argument checks.
