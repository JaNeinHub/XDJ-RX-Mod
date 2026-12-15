# Changelog

## Unreleased

- Web Console: **Download .M3U8** of the play history. Paths are relative to the USB stick root, so the
  playlist works when saved next to the stick's `PIONEER` folder. Entries logged before this build (or
  restored from the console history file) have no path and are skipped.
- UTILITY: **CLUB LIMITER** (OFF / SAFE). A 25 Hz subsonic/DC high-pass and a soft sample-peak
  limiter on the master output, applied in the existing ALSA write hook. It protects a club system
  from overload after heavy EQ/gain boosts; it is a safety net, not an oversampled true-peak limiter.
  Enabling or disabling fades over one audio period.
- Host test for the limiter DSP: `device/libxdjmod/test_club_dsp.sh`.

## Builder page 1.0.1 (2026-11-21)

Fixes from the review in issues #2 to #19. Only the builder page, the docs and the tests change: the mod is still
XDJRX-MOD 1.0, and the install, R1 and R2 files are byte for byte the same as with page 1.0.

- A file that differs from the published build is no longer offered for saving, and the zip is refused (#2).
- R2: the card shows the version that was built. While the version field says something else, R2 and the zip can't
  be saved until you press Rebuild R2 (#12).
- Clearer safety notes: the installer and R1 write only the app area, R2 is a full firmware update. R1 accepts any
  app on the unit (#13). Beat jump needs tracks that show in colour (#8).
- Unpacking has hard size limits, so a crafted file can't use up the browser's memory (#14).
- `.gitattributes` keeps LF line ends; `build.py` reads and writes UTF-8 with LF and refuses an updater script with
  CR line ends (#3).
- Tests: R2 2.22 and 2.23 both checked, `pipefail` and completion markers, the CSP check needs a real
  `connect-src` violation (#15, #16, #17).
- pako's licence text is in the page (#19).

## XDJRX-MOD 1.0 (2026-11-13)

First public release. For the XDJ-RX (first model) on Pioneer's firmware 2.21.

New in UTILITY:
- CUE MODE: NORMAL / SPLIT / SPLIT STEREO (PX5-style: master in stereo while nothing is cued).
- MASTER LEVEL DISPLAY: PRE / POST MASTER LEVEL.
- MASTER MONO, BOOTH MONO.
- DISPLAY REFRESH: 20 / 30 FPS.
- WAVEFORM COLOR: BLUE / RGB / 3-BAND, from rekordbox's colour waveform data.
- WAVEFORM SCROLL: ORIGINAL / SMOOTH.
- BEAT JUMP A / B (1 to 32 beats) on the pads, SHIFT + AUTO BEAT LOOP.
- JOG LIGHT: TOUCH / ON AIR.

Also:
- Safe start: after a hung start, or a switch-off within the first minute, the next start runs without the mod.
- Bug-report log, written only while a folder `xdjmod-capture` is on a stick.
- The web builder: builds the install, restore (R1) and emergency (R2) files in the browser, offline.
