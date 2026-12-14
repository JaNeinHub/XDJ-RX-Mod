# SPEC — XDJ-RX mod feature rollout

## Goal

Add the requested ideas from the community projects to the XDJ-RX (first model, firmware 2.21) mod,
in order of increasing risk, without breaking Pioneer's player or the existing mod.

## Scope

- In scope: UTILITY rows, audio DSP in the existing ALSA write hook, display/browse/transport features
  that can be verified against the known `rbp` 2.21 code map, documentation, and the offline builder.
- Out of scope: anything that needs a different firmware architecture (PC/emulator-only features),
  Pioneer firmware redistribution, rootfs/bootloader changes.

## Constraints

- The installer may only replace the app area (`/dev/mtd7`); safe start must keep working.
- Every `rbp` patch must compare the expected 2.21 instruction words first; mismatch = feature off.
- Audio path is real-time: no allocation, locks or file I/O; arithmetic and lock-free stores only.
- The builder must remain offline and deterministic; firmware never enters the repository.
- New settings survive power-off in `/root/rbp/xdjmod-hpmode`.

## Acceptance criteria

1. A feature is only marked done when the library cross-compiles with `-Werror`, its off-device tests
   pass, and the builder still builds.
2. New UTILITY rows follow the existing display/commit contract and save/load their value.
3. Audio features are sample-accurate and click-free on enable/disable; they are host-tested.
4. `README.md`, `README-FIRST.txt`, the builder page and `CHANGELOG.md` describe the feature.
5. No secrets, no firmware, no new external dependencies in the repository.

## Current increment

`CLUB LIMITER: OFF / SAFE` — 25 Hz subsonic/DC high-pass + soft sample-peak limiter on the master
output, in the existing `snd_pcm_writei` hook.
