# PLAN

## Architecture (unchanged)

- `device/libxdjmod/xdjmod_core.h` — pure logic and DSP, testable on the host.
- `device/libxdjmod/xdjmod.c` — `LD_PRELOAD` library inside `rbp`: wrappers, patches, UTILITY rows.
- `device/libxdjmod/xdjmod_ext.h` — larger feature modules (FLAC, keys, hot cues, USB, web).
- `device/update` — app-only updater.
- `builder/` — offline web builder; `builder/release/` holds the tested binaries and checksums.

## Verification commands

```sh
device/libxdjmod/test_club_dsp.sh          # host DSP test (any cc)
device/libxdjmod/build.sh                  # zig 0.16.0 cross-build; compares with release only when unchanged
python3 builder/build.py                   # builds the offline page into builder/build/
node --check server.js
```

`builder/tests/verify.sh` additionally needs macOS (`jsc`) and the user's own Pioneer downloads; it
cannot run on this Linux host.

## Release bookkeeping

- A feature change grows `libxdjmod.so`, so `builder/release/libxdjmod.so` and `release.json`
  (`size`, `md5`) are regenerated.
- `expected.json` holds the published install/R1 MD5s. `install` is already `null` on this branch
  (unverified development build); R1 is unaffected by library changes and keeps its published MD5.
- To publish: run `builder/tests/verify.sh` on macOS with `XDJ-RX_v221.zip` and the GPL part `.00`,
  then copy the printed install MD5 into `expected.json`.

## Next increments

1. Auto Gain / ReplayGain (audio path + known mixer calls).
2. M3U8 export of play history in the Web Console.
3. UDP/OSC now-playing bridge.
4. Load Lock / Active Loop after mapping the LOAD code and loop entry call.
5. Renderer work (theme, phase meter, BPM decimals) only after emulator/deck proof.
