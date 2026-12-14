# XDJ-RX (2.21) — feasibility of the requested features

This is the answer to "is it possible, and do we already know how?". It is based on:

- this repository's source (`device/libxdjmod`, `device/update`, `builder/`);
- the `xdj-rx-tools` copy in the workspace (`docs/firmware-mods.md`, `docs/emulator-status.md`,
  `.claude/skills/rbp-binary-internals/SKILL.md`);
- the `xdj-mod-studio` (XDJ-700), `rx3-toolkit` (XDJ-RX3), `cdj-nxs2-qemu`, `cdj3k-emu`,
  `EngineX-OS` and `freedj-3000` copies in the workspace;
- a web search (2026-12-15) for public `rbp` 2.21 analysis.

## The single most important finding

The projects named in the prompt target **other hardware**. Their features are ideas, not code we can
copy:

| Project | Hardware | Why it does not port directly |
| --- | --- | --- |
| `cdj3k-emu` | CDJ-3000 / 1500X (Rockchip RK3399/RK3566, Qt/Linux) | Different CPU, OS, display stack and firmware. It is an emulator, not an XDJ-RX mod. |
| `xdj-mod-studio` | XDJ-700 (firmware 1.15) | Same 800×480 idea, different `rbp`, screen renderer and caves. Theme/track-filter docs are for the 700. |
| `rx3-toolkit` | XDJ-RX3 (firmware 1.19/1.20) | Different player, touchscreen, stems path and update format. |
| `cdj-nxs2-qemu` | CDJ-2000NXS2 and friends (emulator) | Emulator of other players; DSP/transport internals differ. |
| `EngineX-OS` | Denon/Numark/Rane Engine OS | Completely different OS and audio engine. |
| `freedj-3000` | Open-hardware deck (Raspberry Pi 5, Rust) | A new player, not a mod for Pioneer firmware. |

The XDJ-RX (i.MX6, `rbp` 2.21) is covered by **this repository** and `xdj-rx-tools`. We have a verified
address map for the features already in the mod (menu table, waveform columns, key DB, hot-cue/slip
calls, panel LED frames, PCM role, jog light, position). We do **not** have a public, complete
disassembly of `rbp` 2.21, and no public source lists the analyzer/phase-meter/theme entry points. Web
search on 2026-12-15 found only Pioneer release notes and the community repos above, not a symbol map.

The official firmware and GPL key are publicly downloadable (the links in the task work), so we can
obtain `rbp` 2.21 locally and reverse-engineer any missing function. That work is not committed and
must be done on every new hook before it can be considered safe.

## Status by requested item

Legend: **DONE** = already in this repository; **EASY/MEDIUM/HARD** = effort with the knowledge we
have; **NO** = not realistically possible on this hardware/firmware without a different architecture.

| # | Requested feature | Status / verdict |
| --- | --- | --- |
| 1 | THEME: ORIGINAL / XDJ-RX3 / CDJ-3000 | **HARD**. A full skin means replacing the screen renderer (strip the stock draw commands, draw an 800×480 RGB565 frame). The RX frame/vsync path is partly known, but not the draw-command stream or the text/geometry tables. The 700 theme docs do not apply. A limited post-process (palette/accent tint, extra HUD strip) is easier but still needs a safe frame hook. |
| 2 | Gate Cue | **MEDIUM / partially DONE**. Hot Cue E–H on SHIFT + pads already plays on press and exits slip on release. Extending true gate semantics (stop and return to the cue on release) to A–D needs player transport calls; the hot-cue and slip call addresses are known, stop/return is not fully mapped. |
| 3 | Instant Doubles | **HARD**. Needs load-into-deck plus millisecond position/phase copy; player/deck structures are only partly known. High regression risk. |
| 4 | Load Lock | **MEDIUM**. The panel event dispatcher is known (`0x2a47c0`), the LOAD key code is not. Blocking a key is feasible once mapped, but a wrong block is a show-stopper. |
| 5 | Active Loop (rekordbox) | **MEDIUM**. Loops/hot loops are already parsed from ANLZ and Hot Cue Loops already trigger stored loops. Auto-triggering a non-hot-cue loop when the playhead reaches it needs the player's loop entry call. |
| 6 | Dual-decimal BPM + Key-Match highlighter | **HARD for the deck UI**. `bpm100` and Camelot data are already parsed, but the BPM text renderer and the browser-row renderer are not mapped. The Web Console can show full precision today. |
| 7 | CDJ-3000 stacked phase meter | **HARD**. The RX phase-meter drawing code is not mapped; the 700/3000 docs are a different renderer. |
| 8 | Vinyl brake speed curve | **HARD**. Needs the deck rate/time-stretch internals; not mapped. |
| 9 | Bar & phrase countdown overlay | **DONE** (`CUE COUNTDOWN`, HUD on the detail waveform). |
| 10 | Club limiter + subsonic filter | **DONE in this change** (`CLUB LIMITER: OFF / SAFE`). Pure DSP in the existing master ALSA write hook, no `rbp` patch. |
| 11 | Auto Gain / ReplayGain | **MEDIUM**. Tags can be read, but applying per-track gain needs the player load hook and the mixer/channel trim calls; feasible, moderate risk. |
| 12 | Pre-split stems | **NO**. The RX cannot hold/decode several parallel full tracks in its RAM/CPU, and the player decode path is not structured for it. The RX3/700/Denon implementations are not portable. |
| 13 | Pad sample player | **MEDIUM/HARD**. Mixing a WAV into the master PCM is easy; the hard parts are pad event routing, file loading, memory and polyphony. |
| 14 | Key shift ±12 | **HARD**. Real-time pitch shift without tempo change is a heavy DSP job on this CPU; the transport/time-stretch path is not mapped. |
| 15 | Fast NEON analysis | **NO for now**. Exactly as the task says: it needs the analyzer function addresses/instruction bytes from `rbp` 2.21. We do not have them publicly. |
| 16 | Advanced Browse filters | **MEDIUM/HARD**. The key DB is hooked, but filtering/rebuilding the list needs the browse list builder internals. |
| 17 | Played-track marker | **MEDIUM**. Play history already exists; showing a marker in Browse needs the row renderer. |
| 18 | Quick tag list / M3U8 export | **PARTIAL / EASY**. Play history exists and the Web Console exports TXT/CSV; adding M3U8 is small. A live "tag this track" queue still needs Browse UI hooks. |
| 19 | Pro DJ Link / Ableton Link / StageLinQ bridge | **MEDIUM for a bridge**. We can read BPM/position/title and send UDP/OSC today; full protocol peering is a separate project. |
| 20 | LAN drive (SMB/WebDAV) | **NO**. No kernel client; a user-space SMB stack is far too large for the free space/RAM. |
| 21 | Screen saver / dimmer | **MEDIUM**. Needs a safe display path (frame overlay or panel brightness); not mapped yet. |
| 22 | Custom boot splash (RGB565) | **MEDIUM**. The builder already edits the app archive; the splash asset and format must be identified in the firmware. Safe because the bootloader is untouched. |

## Practical order (fastest/safest first)

1. **CLUB LIMITER** — done in this change: no `rbp` patching, host-testable, one UTILITY row.
2. Auto Gain / ReplayGain — reuses the audio path and the known mixer calls.
3. M3U8 export in the Web Console; play history already has the data.
4. UDP/OSC "now playing" bridge (useful without a full Link implementation).
5. Load Lock / Active Loop — after mapping the panel LOAD code and the loop entry call.
6. Gate Cue A–D, Played marker, Browse filters — after mapping the browse renderer.
7. Theme / phase meter / BPM decimals / vinyl brake — full renderer/transport RE, emulator first.
8. Stems, LAN drive, NEON analysis — not realistic with the current knowledge and hardware.

## Safety notes for every future item

- Never patch a site without checking the expected 2.21 bytes first (the existing pattern).
- Real-time audio thread: arithmetic and lock-free stores only.
- Test the DSP off-device first (`device/libxdjmod/test_club_dsp.sh` is the model).
- Anything touching display or transport must be proven in an emulator/deck before release.
