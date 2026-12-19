{name} for the Pioneer DJ XDJ-RX (first model)
================================================

Unofficial. Not affiliated with, endorsed by or supported by Pioneer DJ or AlphaTheta. You use it at
your own risk. Licence: GPL-3.0.

These files were built on your computer from Pioneer's own downloads. Don't pass them on: they contain
Pioneer's firmware. Point people to the builder page instead.


WHAT'S IN THIS FOLDER
---------------------
install/XDJRX.UPD        the mod
restore-R1/XDJRX.UPD     Pioneer's original app back (the normal way to undo the mod)
emergency-R2/XDJRX.UPD   Pioneer's complete official firmware 2.21, numbered {r2} (NOT the mod: last
                         resort only, see below)
build-log.txt            what the builder checked

All three files are called XDJRX.UPD on purpose: the XDJ-RX only looks for that name. Put ONE of them on
the stick at a time.


BEFORE YOU START
----------------
- Your XDJ-RX must run Pioneer's firmware 2.21 (the last one). The installer checks this and refuses
  anything else without writing a single byte.
- Use an otherwise empty USB stick, formatted FAT32 (MS-DOS FAT) with the partition scheme MBR
  (Master Boot Record). FAT32 alone is not enough: a FAT32 stick with a GPT partition table is not
  recognised by the update mode.
    Mac:     Disk Utility > View > Show All Devices > select the stick itself (the top entry, not the
             volume below it) > Erase > Format "MS-DOS (FAT)", Scheme "Master Boot Record".
    Windows: most sticks already are MBR. To check: right-click Start > Disk Management > right-click
             the stick's disk (on the left) > Properties > Volumes > "Partition style". If it says GPT:
             right-click the stick's volume > Delete Volume (this erases the stick; make sure it's the
             stick), right-click its disk > Convert to MBR Disk, then right-click the empty space > New
             Simple Volume > FAT32. (Windows makes FAT32 volumes only up to 32 GB; on a bigger stick a
             32 GB volume is fine.)
- Don't switch the XDJ-RX off while it's writing. A power cut during an update is the one real risk.
  The install and R1 write only the app area, so even then the update mode stays intact and R1 or R2
  still work afterwards. R2 is a full firmware update and rewrites the system too, like any official
  update: run it only on power you trust.


INSTALL
-------
1. Copy install/XDJRX.UPD to the top level of the stick (FAT32 + MBR, not into a folder).
   Name: XDJRX.UPD.
2. Switch the XDJ-RX off. Plug the stick into the DECK 1 USB port.
3. Hold DECK 1 USB STOP and DECK 1 RELOOP/EXIT, and switch the XDJ-RX on. Keep holding until the
   update screen appears.
4. The screen shows "{name}: install", then "Writing ...", then "{name} installed."
   This takes well under a minute: only the app is replaced, not the whole firmware.
5. Switch off, remove the stick, switch on. The mod's settings are in UTILITY.

If it says "{name} was already installed.", nothing was written: the mod is already on.
Over XDJRX-MOD 1.0 it installs directly (no R1 needed), and your settings stay.


THE FIRST MINUTE AFTER SWITCHING ON (SAFE START)
------------------------------------------------
If a start hangs, or the XDJ-RX is switched off within its first minute, the NEXT start runs without
the mod (pure Pioneer), and the one after that is modded again. (The XDJ-RX notes each start in its
settings area; if it can't, because that area is full or damaged, it starts without the mod.)
So: after switching on, leave it on for at least one minute before switching off. If the mod's
UTILITY entries are missing, that start was a safe start; switch off and on once more.

You can also ask for a start without the mod: hold the rekordbox button while switching on and keep
holding it for about 20 seconds. The next normal start has the mod again.


WHAT THE MOD ADDS
-----------------
Everything is set in UTILITY, and all settings survive switching off. After a first install the XDJ-RX
behaves like Pioneer's software until you change something there. The one exception is the track
preview, which only reacts to holding TAG TRACK in the browser.

Sound:
- CUE MODE: NORMAL / SPLIT CUE / SPLIT STEREO.
  SPLIT CUE: Pioneer's built-in split cue, always on: cue left, master right, both in mono.
  SPLIT STEREO: like an Allen & Heath Xone:PX5. Nothing cued = master in stereo; a channel cued = the
  cue's left channel on the left ear, the master's right channel on the right ear. Both decks can be
  cued at once.
  Leave the headphones' MIX knob at the centre in both split modes: towards MASTER it fades out the
  cue side, towards CUE the master side.
- MASTER LEVEL DISPLAY: PRE / POST MASTER LEVEL. POST (Pioneer's) shows the level after the master knob.
  PRE shows the mix before it (A&H style), so you see clipping even with the master turned down: when
  listening only in headphones, or when recording.
- MASTER MONO, BOOTH MONO: NO / YES.

Tracks and pads:
- TRACK LOADING: ORIGINAL / FAST. With FAST a track loads about twice as fast and can be played at once,
  while its hot cues are prepared in the background; each pad lights when its cue is ready. ORIGINAL
  loads exactly like Pioneer's software.
- Track preview: in the browser or the TAG LIST, hold TAG TRACK to hear the highlighted track in the
  headphones. Turn the browse knob while holding to skip 4 seconds per step; let go to stop. A short press
  tags the track as always. Only for tracks on a USB stick exported by rekordbox. It never reaches
  MASTER or BOOTH.
  PREVIEW CUE LEVEL: OFF, -12 dB to +12 dB. At 0 dB it's as loud as a cued channel with TRIM at 12 o'clock.
- BEAT JUMP A, BEAT JUMP B: 1, 2, 4, 8, 16, 32 BEATS. Press SHIFT + AUTO BEAT LOOP to switch the pads to
  beat jump (back A, forward A, back B, forward B); AUTO BEAT LOOP flashes while it's on. Inside an active
  loop, a jump stays inside the loop.
- JOG LIGHT: TOUCH / ON AIR. ON AIR lights the jog ring while the channel's fader and the crossfader
  are open (no touch feedback then).

Display:
- DISPLAY REFRESH: 20 FPS (ORIGINAL) / 30 FPS. 30 FPS also scrolls the waveforms smoothly.
- WAVEFORM COLOR: BLUE (ORIGINAL) / RGB / 3-BAND.
- WAVEFORM SCALE: TRACK / TEMPO. With TEMPO the big waveform follows the tempo slider, so the beats of two
  beatmatched tracks line up across the screen. Together with 30 FPS the scrolling is at its smoothest.
- OVERVIEW LOOP: OFF / SHOW. Marks the loop in the small whole-track waveform.
- SLIP WAVEFORM: ORIGINAL / SPLIT. With SPLIT, while SLIP is on, the top half of the big waveform shows where
  the track will go on when you let go, the bottom half what you hear now.
- MOD VERSION: the installed version of the mod (nothing to set).

Good to know:
- Colour waveforms and beat jump need tracks analysed and exported by rekordbox to a USB stick. A track
  that stays blue has no beat jump.
- Over LINK (rekordbox Export mode) tracks play as always, but the waveform stays blue, and there is no
  beat jump and no preview. WAVEFORM SCALE and SLIP WAVEFORM work.
- With 30 FPS, some things on the screen that run on a timer may run up to 1.5 times as fast.


GETTING BACK TO PIONEER'S SOFTWARE
----------------------------------
Normal way: R1. Same steps as INSTALL with restore-R1/XDJRX.UPD. The screen ends with "Original Pioneer
app restored." Only the app area is rewritten, exactly as Pioneer shipped it. R1 writes over whatever
app is on the unit (any version, damaged or unknown), so it also repairs a broken app. The mod's
settings file stays in the XDJ-RX's settings area: Pioneer's software ignores it, and if you install
the mod again, your mod settings are back.

Last resort: R2 (emergency-R2/XDJRX.UPD). This is Pioneer's complete official firmware 2.21, unchanged
except that it calls itself version {r2}, because the XDJ-RX refuses to install the same version again.
It rewrites the whole system the official way, so the same care applies as for any official firmware
update: never switch off before it says it's finished. Afterwards your XDJ-RX reports {r2} for good,
and a later R2 must have a higher number (the builder page has a field for that). Use it only if R1
doesn't help.
After R2 the install still works: it checks the app on the unit, not the version number, and R2 puts
Pioneer's original app back exactly. No special version of the mod is needed.
Pioneer's own XDJRX.UPD is refused on a 2.21 unit ("already updated") and writes nothing.


ERROR SCREENS (nothing is written in E1 to E4)
----------------------------------------------
E1 unexpected device       not an XDJ-RX partition layout we know
E2 update file damaged     copy the file to the stick again
E3 cannot read app area    try again; if it repeats, report it
E4 unknown app version     your XDJ-RX runs neither stock 2.21 nor XDJRX-MOD 1.0 (another mod is on
                           it): R1 first
E5 write failed            use restore-R1 next
A log of every run is saved on the stick as xdjmod-update.log.


REPORTING A BUG
---------------
1. Make a folder called xdjmod-capture at the top level of your music stick. While it's there, the mod
   writes a log (hook.log) into it: start-up, settings changes and errors. Without the folder, nothing
   is written anywhere.
2. Reproduce the problem with that stick plugged in, then send hook.log, your firmware version, what
   you did and what happened.
Never send firmware files, keys or music.


CHECKSUMS OF YOUR FILES (MD5)
-----------------------------
install/XDJRX.UPD        {md5_install}
restore-R1/XDJRX.UPD     {md5_r1}
emergency-R2/XDJRX.UPD   {md5_r2}
Everyone who builds from the same Pioneer files gets the same checksums.
