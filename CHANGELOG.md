# Changelog

## XDJRX-MOD 2.0 (2026-12-19)

Installs over Pioneer's 2.21 and directly over 1.0; your settings stay. R1 and R2 are the same files as in 1.0. The
details and the reasons behind the changes are in [UPDATE-2.0.md](UPDATE-2.0.md).

New:
- **TRACK LOADING** ORIGINAL / FAST: tracks load about twice as fast and can be played at once, the hot cues are
  prepared in the background.
- **Track preview:** hold TAG TRACK in the browser or the TAG LIST to hear a track in the headphones; the browse knob
  skips. **PREVIEW CUE LEVEL** sets how loud.
- **WAVEFORM SCALE** TRACK / TEMPO: the big waveform follows the tempo slider, so beatmatched tracks line up (#1).
- **OVERVIEW LOOP:** the loop marked in the small waveform.
- **SLIP WAVEFORM** SPLIT: the slip position and what you hear, in one waveform.
- **MOD VERSION** shows the installed version.
- Hold the rekordbox button while switching on to start without the mod.

Changed:
- CUE MODE: SPLIT is now called SPLIT CUE. SPLIT STEREO gives you the cue's left and the master's right channel
  instead of two mono sums, at the same level as the stereo sound, and switches without a click.
- 30 FPS now always scrolls smoothly; the WAVEFORM SCROLL entry is gone.
- Less tearing and fewer hitches under load (#1).
- A first install starts with CUE MODE NORMAL and MASTER LEVEL DISPLAY POST, like Pioneer's software. 1.0 started
  with SPLIT STEREO and PRE.

Fixed:
- Safe start: the library runs only once its start marker is written; if the data partition doesn't take it, that
  start runs without the mod (#5). The health check counts only audio writes that went through (#4).
- Beat jump: a track without a beat grid no longer uses the previous track's grid (#6). The same track unloaded and
  loaded again is in colour with beat jump again (#7). A track re-exported from rekordbox is read again, so a moved
  grid is used without a restart (#9).
- Settings are saved in full or not at all, and a failed save is tried again (#11).
- The bug-report log keeps what a full or pulled stick didn't take, and says how many lines were left out (#18).
- Not changed: the overview stopping at the first empty column is Pioneer's own behaviour (#10).

Builder page and docs:
- Saving R2 asks for confirmation (it is not the mod).
- Corrected: in the split cue modes the headphones' MIX knob does have an effect. Leave it at the centre.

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
