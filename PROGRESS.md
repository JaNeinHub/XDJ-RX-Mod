# PROGRESS

## Done

- [x] Surveyed the workspace, the referenced projects and the existing mod (2026-12-15).
- [x] Web search: no public `rbp` 2.21 disassembly/symbol map; the cited projects target other hardware.
- [x] Wrote `FEASIBILITY.md` (per-feature verdict), `SPEC.md`, `PLAN.md`, `DECISIONS.md`.
- [x] Implemented `CLUB LIMITER: OFF / SAFE`:
  - `device/libxdjmod/xdjmod_core.h`: `struct club_dsp`, 25 Hz high-pass, soft-knee limiter, ramp.
  - `device/libxdjmod/xdjmod.c`: setting parse/save, UTILITY row, master `snd_pcm_writei` hook.
  - `device/libxdjmod/test_club_dsp.c` + `test_club_dsp.sh`.
  - Docs: `README.md`, `README-FIRST.txt`, `builder/ui/page.html`, `CHANGELOG.md`, `device/README.md`.
  - Rebuilt `builder/release/libxdjmod.so`; updated `release.json` (size 237252, md5 3aacba4f…).
  - Added the previously missing `builder/release/xdjlibconv` (built from source, md5 matches release.json).
  - `builder/build.py` builds the page.

## Todo

- [ ] Verify the new library on a real XDJ-RX (or emulator) with `CLUB LIMITER` on/off and heavy EQ/gain.
- [ ] Publish: run `builder/tests/verify.sh` on macOS with the user's firmware + GPL `.00`, then set
      the new install MD5 in `expected.json`.
- [ ] Next feature: Auto Gain / ReplayGain (or M3U8 export — see `PLAN.md`).
- [ ] For renderer/transport features: extract `rbp` 2.21 locally and map the missing entry points.

## Last Verification

- `device/libxdjmod/test_club_dsp.sh` → exit 0: DC blocked, 0 dBFS → 0.8916 steady peak,
  −12 dBFS transparent at 0.2501, ramp reaches 1 then 0.
- `device/libxdjmod/build.sh` → cross-build OK (only the expected "differs from release" notice, because
  the feature changed the library). No warnings with `-Werror`.
- `python3 builder/build.py` → exit 0, page written.
- `node --check server.js` → exit 0.

## Next Atomic Step

Ask the user whether to proceed with the next increment; if yes, start with Auto Gain/ReplayGain or
M3U8 export (see `FEASIBILITY.md` and `PLAN.md`).

## Blockers

None. Firmware/GPL links are reachable; full builder verification needs macOS + the user's downloads
and a real-deck test.
