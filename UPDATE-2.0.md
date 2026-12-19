# XDJRX-MOD 2.0: update report

For the XDJ-RX (first model) on Pioneer's firmware 2.21, like 1.0. This report covers everything that changed since
the last public version, **XDJRX-MOD 1.0**. There was no public 1.1: its fixes are part of 2.0 and listed below.

## At a glance

- **New in UTILITY:** TRACK LOADING, WAVEFORM SCALE, OVERVIEW LOOP, SLIP WAVEFORM, PREVIEW CUE LEVEL, MOD VERSION.
- **New without a menu entry:** track preview from the browser (hold TAG TRACK).
- **Changed:**
  - CUE MODE's SPLIT is now called SPLIT CUE, and SPLIT STEREO keeps each channel's own side.
  - DISPLAY REFRESH 30 FPS now includes the smooth scroll; the WAVEFORM SCROLL entry is gone.
- **Smoother screen:** less tearing, fewer hitches, and an exact scroll and beat grid at 30 FPS.
- **Safety:** a second safe start (hold the rekordbox button while switching on) and the fixes from the GitHub issues
  review (#4–#7, #9, #11, #18).
- **Defaults:** a first install now behaves like Pioneer's software until you change something in UTILITY. 1.0
  started with CUE MODE SPLIT STEREO and MASTER LEVEL DISPLAY PRE; 2.0 starts with NORMAL and POST. The one
  exception is the track preview: it only reacts to a long press that does nothing on a stock unit.

## UTILITY, as it is in 2.0

The mod's entries, in the order they appear in the menu. Values in **bold** are what a fresh install starts with.

| Setting | Options | New / changed |
| --- | --- | --- |
| JOG LIGHT | **TOUCH** / ON AIR | as in 1.0 |
| TRACK LOADING | **ORIGINAL** / FAST | new |
| MASTER LEVEL DISPLAY | PRE / **POST** MASTER LEVEL | starts with POST (1.0: PRE) |
| MASTER MONO, BOOTH MONO | **NO** / YES | as in 1.0 |
| CUE MODE | **NORMAL** / SPLIT CUE / SPLIT STEREO | starts with NORMAL (1.0: SPLIT STEREO), one value renamed, SPLIT STEREO changed |
| PREVIEW CUE LEVEL | OFF, −12 dB … **0 dB** … +12 dB (3 dB steps) | new |
| BEAT JUMP A, BEAT JUMP B | 1 to 32 beats (**1** and **4**) | as in 1.0 |
| DISPLAY REFRESH | **20 FPS (ORIGINAL)** / 30 FPS | 30 FPS includes the smooth scroll |
| WAVEFORM COLOR | **BLUE (ORIGINAL)** / RGB / 3-BAND | as in 1.0 |
| WAVEFORM SCALE | **TRACK** / TEMPO | new |
| OVERVIEW LOOP | **OFF** / SHOW | new |
| SLIP WAVEFORM | **ORIGINAL** / SPLIT | new |
| MOD VERSION | the installed version (read only) | new |
| ~~WAVEFORM SCROLL~~ | | removed: part of 30 FPS now |

Your settings from 1.0 are kept when you install 2.0 over it, including CUE MODE and MASTER LEVEL DISPLAY. Only if
you never changed any of the mod's settings do the new starting values apply. The old WAVEFORM SCROLL setting is
ignored.

## New features

### TRACK LOADING: background hot cues and fast load

**What stock does:** loading a track with hot cues takes 3–4 seconds. The XDJ-RX reads the hot cues A to D one
after another, about 0.6 s each. Meanwhile it moves the deck to each cue, and PLAY and the pads do nothing until all
four are done.

**With FAST:**
- **The deck is playable once the track itself has loaded.** The hot cues are prepared in the background, in order,
  and each pad lights when its cue is ready. The display stays on the track position the whole time; it doesn't
  jump to the cues.
- **The track itself loads about twice as fast.** On our unit, from the load to a playable deck took 0.4–0.6 s with
  FAST, against 0.9–1.4 s with ORIGINAL. Stock slows its own decoding on purpose during a load, so that the
  display keeps the CPU. FAST lets the decoder run at full speed on the second CPU core for the moment of the load.
  Afterwards everything is set back to Pioneer's values.
- **The audio is Pioneer's.** The mod uses the XDJ-RX's own decoder for the hot cues. The audio behind each pad is
  bit-identical to what stock prepares, from the same positions.

**ORIGINAL** loads exactly like stock: none of the mod's loading code runs.

**Design notes:**
- In development builds the fast load was a separate switch. It's now part of TRACK LOADING on purpose, so that
  ORIGINAL really is stock and the two can be compared fairly.
- PLAY pressed before the track itself has loaded is still ignored, as on stock.
- A change takes effect from the next load.

### Track preview from the browser

Listen to a track in the headphones without loading it onto a deck.

- **Start and stop:** in the browser or in TAG LIST, hold **TAG TRACK** (about 0.2 s). The highlighted track plays
  from its start in the headphones. Let go and it stops.
- **Skip:** turn the browse knob while holding to skip through the track in 4-second steps.
- **TAG TRACK still tags:** a short press tags the track as before, applied when you let go. Outside the browser
  and TAG LIST, TAG TRACK is untouched.
- **Mixing:** the preview is added to the headphone signal like a third cued channel, so a cued deck stays audible.
  It follows HEADPHONES LEVEL and HEADPHONES MIX. In SPLIT CUE and SPLIT STEREO it's on the cue side.
- **PREVIEW CUE LEVEL** sets its loudness. 0 dB sounds like a cued channel with TRIM at 12 o'clock; OFF turns the
  preview off completely.

**Design notes:**
- **Master and booth are safe by design.** The preview is mixed into the headphone output only, after Pioneer's
  headphone processing, so it can't reach MASTER or BOOTH.
- **No extra decoder.** It uses the XDJ-RX's own decoder (MP3, AAC/M4A, WAV, AIFF), so no third-party decoder was
  added.
- **Supported sources:** tracks on a USB stick exported by rekordbox. Tracks played from rekordbox over LINK aren't
  supported.
- **Why the preview is on by default:** every other new setting starts with Pioneer's behaviour. A held TAG TRACK does
  nothing on a stock unit, so nothing changes until someone uses it on purpose.

### WAVEFORM SCALE: TRACK / TEMPO

- **TRACK (stock):** the big waveform is drawn by track time. A track pitched up or down still scrolls at its
  original scale, so two beatmatched tracks show beat grids of different widths.
- **TEMPO:** each deck's waveform is scaled by its own tempo, as on newer players. When two tracks are beatmatched,
  their beats are the same distance apart on screen and line up. The scale follows the tempo fader live. This is the
  answer to the "drifting waveform" reports (#1).

### OVERVIEW LOOP: OFF / SHOW

**SHOW** marks the active loop on each deck's overview strip (the small whole-track waveform). This covers normal
loops, hot cue loops and memory loops, so you can see where a loop sits in the track. Very short loops get a
minimum width, so they stay visible.

### SLIP WAVEFORM: ORIGINAL / SPLIT

With SLIP on, stock mirrors the big waveform and shows the same thing in both halves. **SPLIT** works like newer
players:
- the **top half** shows where the track will continue when you let go (the slip position);
- the **bottom half** shows what you hear now (a scratch, a reverse, a loop).

When you let go, the halves join again.

### MOD VERSION

A read-only line right before Pioneer's VERSION No. It shows which mod version is installed, so you can see at a
glance that the unit is modded. Pushing the knob there does nothing.

## Changed features

### CUE MODE: SPLIT is now SPLIT CUE

- **Name only for SPLIT:** the value is now called SPLIT CUE, so it can't be mistaken for SLIP WAVEFORM's SPLIT in
  the same menu. It works exactly as before, and your saved setting carries over.
- **SPLIT STEREO keeps each channel's own side.** With a channel cued, the left ear now gets the cue's left channel
  and the right ear the master's right channel. In 1.0 each side was summed to mono. So the levels match the stereo
  sound you hear with nothing cued, and 1.0's level trim is no longer needed.
- **Short crossfade when the split switches:** when a cue goes on or off, SPLIT STEREO switches between stereo and
  split with an 11 ms crossfade, so there is no click.

### DISPLAY REFRESH: 30 FPS includes the smooth scroll

1.0 had a separate WAVEFORM SCROLL entry (ORIGINAL / SMOOTH). 30 FPS without the smooth scroll could look like
20 FPS, because late frames were skipped. So 30 FPS now always scrolls smoothly, and the entry is gone. At 20 FPS (ORIGINAL) the waveform moves the way Pioneer draws it.

**Why 30 FPS stays off by default:** new display settings start with Pioneer's behaviour, and this way the
difference shows at once when you turn it on.

## Smoother screen (no menu entry)

The first two parts are always on, at 20 and at 30 FPS. The exact scroll and the exact beat ticks need 30 FPS and
WAVEFORM SCALE TEMPO.

- **Less tearing.**
  - **Why it tears:** the screen has one buffer, so each finished picture is copied in while the display is being
    read out.
  - **What 1.0 did:** it timed that copy against a model of the display refresh. Under heavy load, the model could
    lose its timing, and a tear line came back.
  - **What 2.0 does:** the model now holds its timing under load. In a stress test it stayed exact for over 15
    minutes, and tearing is almost gone.
- **Fewer hitches during loads.** The deck decoders work in bursts and could hold off the drawing thread for 10–20
  ms, so some pictures stayed on screen for an extra refresh. The drawing now runs at a priority just above the
  decoders. TRACK LOADING FAST keeps loads quick on top of that.
- **Exact scroll** (30 FPS with WAVEFORM SCALE TEMPO).
  - **The problem:** the waveform can only move by whole columns. At full zoom that's 5 per picture, plus an extra
    column every 25 pictures, at a different moment on each deck. That shows as a slight "push and pull" between the
    two decks.
  - **What 2.0 does:** it adjusts the scale by 0.8 %, so every picture moves exactly 5 columns at full zoom, and just
    as evenly at the other zoom levels. This holds in loops, with SLIP and while switching MASTER.
- **Exact beat ticks** (with the exact scroll).
  - **What stock does:** stock places each beat tick only to within about a column. So two beatmatched decks
    could show their ticks a column apart.
  - **What 2.0 does:** it places each tick from the track's beat grid. In a measurement, 1 of 1,022 beat pairs was a
    column apart, against 19 of 330 with stock's ticks.
  - **Also fixed:** stock occasionally drops or doubles a tick; that's gone too.

## Safety and fixes

### Second safe start: hold rekordbox while switching on

- **How:** hold the **rekordbox** button while switching on (about 20 seconds, until the unit has started). That
  start runs without the mod, and the next normal start is modded again.
- **Why:** you no longer have to provoke a hung start or a switch-off within the first minute. That first safe start
  still works as in 1.0.

### Fixes from the issues review

| Issue | Fix |
| --- | --- |
| #4 | The safe start's health check counts an audio period only after it was really written. |
| #5 | If the safe-start marker can't be written, the unit starts without the mod instead of starting modded without protection. |
| #6 | A track without a beat grid no longer inherits the previous track's grid for beat jump. |
| #7 | A track taken off a deck and loaded again shows its colours and has beat jump again. |
| #9 | A track re-analysed and re-exported during a session gets its new waveform and grid. Copies are told apart by the files' size and time. |
| #11 | Settings are written to a temporary file and renamed only when the write is complete. If saving fails, the old file stays and the mod tries again every 5 s. |
| #18 | The bug-report log keeps lines that couldn't be written (stick full or pulled) and tries again. Lines it has to drop are counted in the log. |

#10 is unchanged: the overview strip ends at the first silent column on purpose, because stock does the same.

## Known limitations

- **Colour waveforms and beat jump** still need tracks analysed and exported by rekordbox to a USB stick. Other tracks
  stay blue, and beat jump only works on tracks that show in colour.
- **Over LINK (rekordbox Export mode)** the waveform stays blue and there is no beat jump, because the mod reads the
  colours and the beat grid from the files on the stick. Playing, WAVEFORM SCALE and SLIP WAVEFORM work. One deck can
  play from LINK and the other from USB.
- **In HID mode** (rekordbox dj) the overview is Pioneer's blue one.
- **In the split cue modes** the headphones' MIX knob still has an effect: towards MASTER it fades out the cue side,
  towards CUE the master side. Leave it at the centre. (1.0's instructions said it had no effect; that was wrong.)
- **The exact scroll and ticks** need 30 FPS with WAVEFORM SCALE TEMPO. Other combinations draw as before. The exact
  ticks also need the beat grid from the stick; over LINK you see Pioneer's ticks.
- **GUI timers at 30 FPS:** Pioneer's software advances its screen timers by a fixed 50 ms per picture. At 30 FPS
  some timed screen elements may run faster than intended. This is unchanged in 2.0.
- **Left out for now:**
  - An FX loop (send and return through BOOTH OUT and an input) works in development but isn't easy enough to use
    yet.
  - A MASTER BALANCE entry was dropped. Pioneer's balance function turned out to be unused code in 2.21, and nobody
    asked for it.

## How we tested

- **On the Mac, for every build:**
  - The library's core logic has its own test suite, run with address, undefined-behaviour and thread sanitizers.
  - ARM emulator checks run the mod's maths against the XDJ-RX's own code: waveform, position, beat jump, hot cue
    loading, ticks.
  - The installer and safe start are tested in a simulator, and the finished package is checked member by member.
- **On the XDJ-RX:**
  - Every feature ran on a real unit, with scripted checks: screenshots, frame timing, audio recordings of the
    outputs, load times.
  - It was also used in long normal sessions.
  - Release builds contain no development or measurement tools. The bug-report log works as in 1.0 and is only
    written while an `xdjmod-capture` folder is on a stick.

## Installing and going back

- **Same as 1.0:** build the files with the builder page from Pioneer's own downloads, copy `install/XDJRX.UPD` to
  a FAT32/MBR stick and update.
- **Installs over:** stock 2.21 and 1.0. Your settings are kept.
- **Going from 2.0 back to 1.0:** R1 first, then 1.0.
- **R1** puts Pioneer's original app back, as before. It accepts any app on the unit, including 2.0.
- **R2** is unchanged.
