# XDJRX-MOD

An unofficial software mod for the **Pioneer DJ XDJ-RX** (the first model, firmware 2.21). It adds new settings to
the UTILITY menu: split cue modes, colour waveforms, faster loading, track preview, beat jump and more. Pioneer's own software keeps
running unchanged; the mod works alongside it.

> **Unofficial.** Not affiliated with, endorsed by or supported by Pioneer DJ or AlphaTheta. You install it at your
> own risk. Licence: [GPL-3.0](LICENSE).

## What it adds

All settings are in **UTILITY** and are kept when you switch off. After a first install the XDJ-RX behaves like
Pioneer's software until you change a setting. The one exception is the track preview, which only reacts to holding
TAG TRACK in the browser.

| Setting | Options (**bold** = after a first install) |
| --- | --- |
| JOG LIGHT | **TOUCH** / ON AIR |
| TRACK LOADING | **ORIGINAL** / FAST |
| MASTER LEVEL DISPLAY | PRE / **POST** MASTER LEVEL |
| MASTER MONO, BOOTH MONO | **NO** / YES |
| CUE MODE | **NORMAL** / SPLIT CUE / SPLIT STEREO |
| PREVIEW CUE LEVEL | OFF, −12 dB to +12 dB (**0 dB**) |
| BEAT JUMP A, BEAT JUMP B | 1 to 32 beats, on the pads (SHIFT + AUTO BEAT LOOP) |
| DISPLAY REFRESH | **20 FPS (original)** / 30 FPS |
| WAVEFORM COLOR | **BLUE (original)** / RGB / 3-BAND |
| WAVEFORM SCALE | **TRACK** / TEMPO |
| OVERVIEW LOOP | **OFF** / SHOW |
| SLIP WAVEFORM | **ORIGINAL** / SPLIT |
| MOD VERSION | shows the installed version |

- **TRACK LOADING FAST** loads tracks about twice as fast. You can play at once while the hot cues are prepared in
  the background.
- **Track preview:** hold **TAG TRACK** in the browser or the TAG LIST to hear the highlighted track in the
  headphones, without loading it. Turn the browse knob while holding to skip. A short press still tags.
- **SPLIT CUE** is Pioneer's built-in split cue, always on: cue left, master right, both in mono.
- **SPLIT STEREO** works like an Allen & Heath Xone:PX5. With nothing cued you hear the master in stereo. When a
  channel is cued, you hear the cue's left channel on the left and the master's right channel on the right.
- **MASTER LEVEL DISPLAY PRE** shows the mix before the master knob (A&H style), so you see clipping even with the
  master turned down: when listening only in headphones, or when recording. POST is Pioneer's meter.
- **30 FPS** also scrolls the waveforms smoothly. Together with **WAVEFORM SCALE TEMPO** the scrolling is at its
  smoothest.
- **WAVEFORM SCALE TEMPO** makes the big waveform follow the tempo slider, so the beats of two beatmatched tracks
  line up across the screen.
- **SLIP WAVEFORM SPLIT** shows, while SLIP is on, where the track will go on (top half) and what you hear now
  (bottom half).

Limits:

- **Colour waveforms** and **beat jump** need tracks analysed and exported by rekordbox to a USB stick. A track that
  stays blue has no beat jump.
- **Over LINK** (rekordbox Export mode) tracks play as always, but the waveform stays blue, and there is no beat jump
  and no track preview. WAVEFORM SCALE and SLIP WAVEFORM work.
- **With 30 FPS**, some things on the screen that run on a timer may run up to 1.5 times as fast.

The full description of each setting is in `README-FIRST.txt`, which the builder puts next to your files.

## How you get it

This repository contains **nothing from Pioneer**: no firmware, no keys. You build the update files yourself, on
your own computer, from two files you download from Pioneer/AlphaTheta. The builder is a single web page that runs
offline in your browser. It sends nothing anywhere; the page's security policy blocks every network connection.

1. Download `xdjrx-mod-builder.html` from this repository's
   [Releases](https://github.com/JaNeinHub/XDJ-RX-Mod/releases) page.
2. Open it in a current browser (Safari, Chrome, Edge or Firefox) by double-clicking it. Nothing to install.
3. Follow the page. It links to Pioneer's two downloads:
   - the **XDJ-RX firmware 2.21** (`XDJ-RX_v221.zip`), from AlphaTheta's support page;
   - one part of Pioneer's **GPL source code** (`pioneer_xdj_rx.tar.gz.00`, version 1.50), from Pioneer's GPL
     page. The builder needs it for the update key.
4. Drop both files on the page and click **Build**. After a few seconds you get three files and instructions.

Every build from the same Pioneer files gives the same files, byte for byte. The page shows "same as the published
build ✓" when yours match the published checksums.

## Installing

You need a USB stick formatted **FAT32 with the partition scheme MBR** (Master Boot Record). FAT32 alone is not
enough: the XDJ-RX's update mode doesn't recognise a FAT32 stick with a GPT partition table. The page and
`README-FIRST.txt` explain how to check and fix this on Mac and Windows.

1. Copy `install/XDJRX.UPD` to the top level of the stick.
2. Switch the XDJ-RX off and plug the stick into the DECK 1 USB port.
3. Hold **DECK 1 USB STOP** and **DECK 1 RELOOP/EXIT**, and switch on. Keep holding until the update screen appears.
4. Wait for "XDJRX-MOD 2.0 installed." (well under a minute), switch off, remove the stick, switch on.

It installs over Pioneer's 2.21 and directly over XDJRX-MOD 1.0; your settings stay.

Don't switch off while it's writing.

## Safety and undoing it

- **The installer and R1 only write the app area.** The XDJ-RX's update mode, kernels and system stay untouched,
  so you can always run another update afterwards. (R2 is different, see below.)
- **It checks before writing.** It refuses anything other than Pioneer's 2.21 app or XDJRX-MOD 1.0, and then
  writes nothing.
- **Safe start.** If a start hangs, or you switch off within the first minute, the next start runs without the mod.
  The one after that is modded again. If the XDJ-RX can't note the start in its settings area (full or damaged),
  it starts without the mod.
- **Start without the mod when you want to.** Hold the **rekordbox** button while switching on and keep holding it
  for about 20 seconds. The next normal start has the mod again.
- **Undo (R1).** `restore-R1/XDJRX.UPD` writes Pioneer's original app back, exactly as shipped. It accepts any app
  on the unit (any version, damaged or unknown), so it also repairs a broken app. The mod's small
  settings file stays in the XDJ-RX's settings area; Pioneer's software ignores it, and a later install picks your
  settings up again.
- **Last resort (R2).** `emergency-R2/XDJRX.UPD` is Pioneer's complete official firmware 2.21. Its only change is a
  higher version number, because the XDJ-RX refuses to reinstall the same version. Unlike the installer and R1, it
  is a full firmware update that rewrites the system, so a power cut during R2 carries the same risk as during any
  official update. Use it only if R1 doesn't help. Afterwards the installer still works: it checks the app on the
  unit, not the version number. The builder asks before it saves R2, so it isn't taken for the installer.
- **The builder refuses to save a file that differs from the published build.** An R2 with a version number that
  has no published checksum is marked "unverified".

Don't share the built files. They contain Pioneer's firmware. Point people to this page instead.

## Reporting a bug

Make a folder called `xdjmod-capture` at the top level of your music stick. While that folder exists, the mod
writes a log (`hook.log`) into it: start-up, settings changes and errors. Without it, the mod writes nothing
anywhere. Reproduce the problem, then open an
issue with:

- `hook.log`;
- your firmware version;
- what you did and what happened.

Never attach firmware files, keys or music.

## Repository layout

| Path | What |
| --- | --- |
| [`builder/`](builder/) | the web builder: its source, the build script and the tests |
| [`device/`](device/) | what runs on the XDJ-RX: the library `libxdjmod.so` (C) and the updater script |
| `LICENSE`, `NOTICE` | GPL-3.0, and what is not included |
| `CHANGELOG.md` | releases |

## Building from source

- **The page:** the repository holds the page's source, not the finished page (that is on the Releases page).
  `python3 builder/build.py` writes it to `builder/build/xdjrx-mod-builder.html`. It needs only Python 3. The page
  built from a release tag is byte for byte the page attached to that release. See
  [`builder/README.md`](builder/README.md).
- **The library:** `device/libxdjmod/build.sh` cross-compiles it with zig 0.16.0 and compares the result with the
  library inside the builder. See [`device/README.md`](device/README.md).
- **Checking the builder (macOS):** `builder/tests/verify.sh <XDJ-RX_v221.zip> <GPL part .00 zip>` runs the
  builder's code on Pioneer's files outside the browser. It compares the outputs with the published checksums.

## Credits

- [pako](https://github.com/nodeca/pako) 2.1.0 (MIT and Zlib licence) for gzip in the browser.
- [xdj-rx-tools](https://github.com/thomas-alrek/xdj-rx-tools) for inspiration.
