# fmdsp: FM synthesis core

## Goal

`fmdsp` is meant to grow into a live-coding DSP and a controller for DX7-compatible FM synths such as the M-VAVE FM-1. The first phase is the synthesis core only: C11 (C99 with a fallback, see README), integer arithmetic, no heap allocation while rendering or changing parameters.

## First-phase scope

- Fixed-point integer 6-operator model; fixed routing of 3 modulator→carrier pairs: `op0→op1`, `op2→op3`, `op4→op5`. Output = sum of carriers `op1`/`op3`/`op5`, saturated to int16.
- Operator parameters: `ratio_q16` (Q16.16 frequency ratio, 0..32×) and `level_q15` (0..32767). The base frequency is given at render time as `base_hz_q16`; the sample rate is stored in the voice (8000-192000 Hz).
- Sine is a fixed Q15 quarter-wave table (65 values) with integer interpolation. Rendering uses no floating point, so results are deterministic across architectures.
- Live parameters live in `FmdspLive`: `_Atomic int32_t params[12]` plus `_Atomic int32_t attack_frames/release_frames`. At the start of each block the audio code takes an atomic snapshot of each parameter (no lock or heap). The snapshot is not atomic across parameters. Writers go through `fmdsp_live_publish`/`fmdsp_live_set`/`fmdsp_live_set_envelope`, which validate ranges.
- Deterministic fixed-point amplitude envelope: linear attack 0→32768 over `attack_frames` (0 means full immediately), sustain until `fmdsp_voice_release`, then a linear release from the level at release time to 0 over `release_frames` (0 means zero immediately). All `uint32_t`/int32, no allocation.
- Voice state (`FmdspVoice`) holds a 32-bit phase per operator, the sample rate, and envelope state (`env_pos`, `env_level_q15`, `releasing`, `release_pos`, `release_start_q15`), all fixed and preallocated.

## First-phase limits

- No CoreMIDI/BLE sending yet, no DX7/FM-1 155-byte SysEx packing, no full DX7 algorithm enum, no per-operator envelope or full ADSR (the existing envelope is only per-voice amplitude attack/release), no LFO, and no effects. FM-1 SysEx packing is postponed until a device dump or verifiable reference is available.
- No audio device callback yet. A CoreAudio/ALSA/`/dev/dsp` backend or an offline test can call `fmdsp_render`.

## Core API

- `fmdsp_patch_init_default/validate/set_op/set_envelope`: validated canonical patch.
- `fmdsp_live_init/publish/set/set_envelope`: atomic parameter publishing to the audio state.
- `fmdsp_voice_init/reset/release`: voice phase state; `release` starts the envelope release phase.
- `fmdsp_render(voice, live, base_hz_q16, out, frames)`: renders an int16 block (`frames` samples) without allocation.

## File layout

- `DESIGN.md`: this document.
- `fmdsp.h`, `fmdsp.c`: fixed-point FM core + envelope + atomic live params.
- `fmdsp_cli.c`: offline CLI that renders `int16_t` little-endian PCM to stdout/`--out` (`--frames`, `--rate`, `--freq` 1-65535 Hz (32-bit Q16.16 limit), `--attack`, `--release`, `--release-at`, `--op OP:RATIO_Q16:LEVEL_Q15`, `--out`).
- `test_fmdsp.c`: tests for patch validation, deterministic rendering (including a golden checksum that must match on every platform), modulation, attack/release envelope, live parameter updates (single-threaded), and argument validation.
- `test_cli.sh`: tests for PCM file determinism, golden PCM checksums, output size, zero release tail, stdout, invalid arguments with their usage text, and write errors.
- `Makefile`: `make test` (unit + CLI), `fmdsp_cli` target.

## Next steps

- Per-operator envelope (DX7 EG 4-rate/4-level), LFO and DX7 algorithms, then 155-byte SysEx + checksum after verifying an FM-1 dump.
- Audio/CoreMIDI backend when a device loop is available.
