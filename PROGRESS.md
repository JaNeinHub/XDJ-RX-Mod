# PROGRESS

## Done

- [x] Surveyed the workspace, the referenced projects and the existing mod.
- [x] `CLUB LIMITER: OFF / SAFE` (25 Hz subsonic/DC high-pass + soft sample-peak limiter on master),
      host-tested, cross-built, packaged.
- [x] Web Console `Download .M3U8` of the play history (paths relative to the USB root, session).
- [x] Downloaded the official XDJ-RX 2.21 firmware and the GPL 1.50 source; extracted `rbp` and
      verified SHA-256 `4f62aa71ef8c7246536e87950939cc081b1850b22502a3780851c20c35b18dd7`.
- [x] Built `split_all` + `rtti_all`: 14,796 function starts, 497 RTTI classes, 693 vtables,
      3,303 virtual functions; 3,948 strings.
- [x] Generated `docs/re/`: `RBP_2.21_FEATURES.md`, `RBP_2.21_FUNCTIONS.md`,
      `RBP_2.21_ALL_FUNCTION_ADDRESSES.md`, `RBP_2.21_FULL_DISASSEMBLY.md`,
      `RBP_2.21_CLASSES.md`, `RBP_2.21_STRINGS.md`, `RBP_2.21_KEY_XREFS.md`,
      `RBP_2.21_VALIDATION.md`, `README.md`.

## Todo

- [ ] Verify the new library on a real XDJ-RX (or emulator) with `CLUB LIMITER` on/off, heavy EQ/gain,
      and the Web Console M3U8 export.
- [ ] Publish: run `builder/tests/verify.sh` on macOS with the user's firmware + GPL `.00`, then set
      the new install MD5 in `expected.json`.
- [ ] Next features (see `docs/re/RBP_2.21_FEATURES.md`): Active Loop (`0x54814`/`0x548d8`),
      Load Lock (`0x420d` + `0x2a47c0`), Auto Gain (`0x57744`), Screen Saver
      (`ui::ScreenSaverManager`), Pro DJ Link bridge.
- [ ] For renderer features (theme, phase meter, dual-decimal BPM): implement from the disassembly
      and prove in the emulator first.

## Last Verification

- `device/libxdjmod/test_club_dsp.sh` → exit 0 (DC blocked, 0 dBFS → 0.8916, −12 dBFS transparent).
- `device/libxdjmod/build.sh` → exit 0, "same as builder/release/libxdjmod.so" (md5 ca0b52f2…).
- `python3 builder/build.py` → exit 0, page built.
- `node --check server.js` → exit 0.
- `docs/re/RBP_2.21_VALIDATION.md` → SHA match; 14,796 starts; 3,303/3,303 vtable slots resolve;
  all documented byte checks OK.

## Next Atomic Step

Test on hardware/emulator; then implement **Active Loop** using `DjEngineIF::setActiveLoop`
(`0x54814`) and `clearActiveLoop` (`0x548d8`) with the existing cue parser.

## Blockers

None. Full builder verification needs macOS + the user's downloads; real-deck test pending.
