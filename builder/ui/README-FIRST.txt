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
emergency-R2/XDJRX.UPD   Pioneer's complete official firmware 2.21, numbered {r2} (last resort, see below)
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


THE FIRST MINUTE AFTER SWITCHING ON (SAFE START)
------------------------------------------------
If a start hangs, or the XDJ-RX is switched off within its first minute, the NEXT start runs without
the mod (pure Pioneer), and the one after that is modded again. So: after switching on, leave it on
for at least one minute before switching off. If the mod's UTILITY entries are missing, that start was
a safe start; switch off and on once more.


WHAT THE MOD ADDS (all in UTILITY)
----------------------------------
- CUE MODE: NORMAL / SPLIT / SPLIT STEREO.
  SPLIT: Pioneer's built-in split cue, always on: cue left, master right.
  SPLIT STEREO: like an Allen & Heath Xone:PX5. Nothing cued = master in stereo (4 dB quieter, so it
  matches the cue level); a channel cued = cue left, master right. Both decks can be cued at once.
  In both split modes the CUE/MASTER knob has no effect.
- MASTER LEVEL DISPLAY: PRE / POST MASTER LEVEL. PRE shows the mix before the master knob (A&H style).
- MASTER MONO, BOOTH MONO: NO / YES.
- CLUB LIMITER: OFF (default) / SAFE. Inserts a 25 Hz subsonic/DC high-pass and a soft sample-peak
  limiter (about -1 dBFS, 1 ms attack, 150 ms release) on the master output. It protects a club system
  from overload after heavy EQ/gain boosts; it is not an oversampled true-peak limiter, so leave headroom
  as usual. Switching it on or off fades over one audio period (no click).
- DISPLAY REFRESH: 20 FPS (ORIGINAL) / 30 FPS (default) / 60 FPS. Automatically scales UI timers to real
  wall-clock time at 30/60 FPS so animations and blinking keep their original speed.
- SCREEN SYNC: OFF (default) / 1.5 MS / 3.0 MS / 4.5 MS / 6.0 MS. Aligns framebuffer copies ahead of VSync
  on Core 0 to reduce or eliminate horizontal waveform tearing at 30/60 FPS.
- WAVEFORM COLOR: BLUE (ORIGINAL) / RGB / 3-BAND / DENON STYLE. Needs tracks analysed and exported by
  rekordbox with colour waveform data; other tracks stay blue. DENON STYLE uses the Denon Engine OS /
  Prime 4 palette (electric blue bass, emerald green mids, crisp white highs) on both .2EX 3-band and
  .EXT RGB tracks.
- WAVEFORM BRIGHT: NORMAL (default) / DIM. Club night-mode waveform dimming (~56% brightness) across
  all colour modes (BLUE, RGB, 3-BAND, DENON STYLE) on both detail and overview waveforms.
- WAVEFORM SCROLL: ORIGINAL / SMOOTH.
- BEAT JUMP A, BEAT JUMP B: 1, 2, 4, 8, 16, 32 BEATS. Press SHIFT + AUTO BEAT LOOP to switch the pads to
  beat jump (back A, forward A, back B, forward B); AUTO BEAT LOOP flashes while it's on. Needs tracks
  with a beat grid and colour waveform data (analysed and exported by rekordbox); a track that stays
  blue has no beat jump. Inside an active loop, a jump stays inside the loop.
- JOG LIGHT: TOUCH / ON AIR. ON AIR lights the jog ring while the channel's fader and the crossfader
  are open (no touch feedback then).
- FLAC / HI-RES WAV: OFF / ON (default ON). Enables FLAC playback (with Vorbis tags and folder listing)
  plus Hi-Res WAV (PCM 16/24/32-bit, IEEE float 32/64-bit, 8-192 kHz with windowed-sinc decimation).
- KEY DISPLAY: CLASSIC / CAMELOT (default CLASSIC). Shows keys in Camelot notation (1A-12B) on decks,
  track info, browser KEY lists, sorting and harmonic matching.
- HOT CUE COLORS: OFF / ON (default ON). Renders Hot Cues A-H in their rekordbox colours on both the
  detail and overview waveforms.
- CUE COUNTDOWN: OFF (default) / ON. Shows a live bars/beats countdown HUD badge (e.g. > 4.2B) in the
  top-right of the detail waveform counting down to the next upcoming Memory or Hot Cue.
- HOT CUE E-H: OFF / ON (default OFF). Hold SHIFT + Hot Cue pads A-D to trigger Hot Cues E, F, G, H
  (works with Slip mode too).
- HOT CUE LOOPS: OFF (default) / ON. Activates stored Hot Loops (start + end loop region) when pressing
  Hot Cue pads A-D (and E-H when HOT CUE E-H is enabled).
- FOLDER CONTENTS: HIDDEN / SHOW (default SHOW). Shows the rekordbox Contents directory in [FOLDER] view.
- EXFAT USB: OFF / ON (default OFF). Auto-mounts exFAT USB sticks in userspace via bundled mount.exfat-fuse
  (zero rootfs edits, pinned to Core 0 at nice 19, safely detaches stale mounts if hot-pulled).
- NTFS USB: OFF (default) / ON (READ-ONLY) / ON (READ-WRITE). Auto-mounts NTFS USB sticks in userspace via
  bundled low-level lowntfs-3g (installed as ntfs-3g; zero rootfs edits, lower RAM, pinned to Core 0 at
  nice 19). Read-Only protects the filesystem on sudden unplug; Read-Write automatically falls back to
  Read-Only if a Windows drive is dirty/hibernated.
  Note: firmware update mode itself still requires a FAT32 + MBR stick.
- VIRTUAL DJ USB: OFF (default) / ON. Read-only on-the-fly converter for Virtual DJ USB sticks
  (VirtualDJ/database.xml + M3U/M3U8 playlists, BPM, beatgrids & cues) into /tmp/xdjlib in RAM.
- ENGINE DJ USB: OFF (default) / ON. Read-only on-the-fly converter for Denon Engine DJ / Prime USB
  sticks (Engine Library/Database2/m.db: tracks, playlists, BPM, beatgrids, cues, loops & overview
  waveforms) into /tmp/xdjlib in RAM.
- RB PLUS USB: OFF (default) / ON. Read-only on-the-fly converter for rekordbox 6.8+/7 Device Library
  Plus / OneLibrary USB drives (PIONEER/rekordbox/exportLibrary.db) into export.pdb in RAM while reusing
  the stick's existing USBANLZ files. Zero bytes are ever written to the USB library stick.
- SAVE PLAYLIST: OFF (default) / ON PENDRIVE / ON CONSOLE WEBGUI. Logs tracks played (>= 20s or >= 10s
  On-Air) with timestamp, Deck and BPM to a writable USB stick (xdjmod-playlist.txt) or to the console
  for Web Console download.
- PLAYLIST HISTORY: 10 / 50 / 100 (default) / 200 / 500. Sets the saved/exported play history limit;
  synced live between the XDJ-RX UTILITY menu and the Web Console.
- WEB CONSOLE: OFF (default) / ON. Lightweight LAN booth dashboard at http://<IP>:8080 (Core 0, nice 19):
  live Deck 1 & 2 Now Playing + OBS text endpoint (/api/nowplaying.txt), Play History table & TXT/CSV/M3U8
  download, live History Limit & Save Mode sync, Settings Backup/Restore, and Virtual Library status.
- SSH SERVER: OFF / ON. Starts an ultra-minimal Dropbear SSH + embedded SFTP v3 server on TCP port 22
  over Ethernet (eth0), pinned to Core 0 at lowest priority (nice 19). Shows the current IPv4 address
  when ON. Disabled by default; no default PIN is shipped.
- SSH ROOT PIN: Manage the 4-digit root SSH/SFTP PIN without a keyboard:
  - NEW RANDOM PIN: generates a random 4-digit PIN and displays it on screen.
  - ENTER PIN: 0..9: enter a custom 4-digit PIN one digit at a time using the Browse knob (CLEAR PIN DRAFT
    resets an incomplete entry).
  Connect with: ssh root@<IP>  or  sftp root@<IP>  (using the 4-digit PIN as the root password).
All settings survive switching off.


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
Pioneer's own XDJRX.UPD is refused on a 2.21 unit ("already updated") and writes nothing.


ERROR SCREENS (nothing is written in E1 to E4)
----------------------------------------------
E1 unexpected device       not an XDJ-RX partition layout we know
E2 update file damaged     copy the file to the stick again
E3 cannot read app area    try again; if it repeats, report it
E4 unknown app version     your XDJ-RX doesn't run stock 2.21 (or another mod is on it): R1 first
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
