#!/usr/bin/env python3
"""Analyse an XDJ-RX `rbp` 2.21 binary and write a complete function/address report.

This is a read-only helper for the community reverse-engineering workflow
(thomas-alrek/xdj-rx-tools: tools/decomp/split.py + rtti.py). It never modifies rbp and it
does not download or ship Pioneer firmware.

Inputs (all produced in a private tree):
  --rbp        the extracted rbp (2.21: sha256 4f62aa71...)
  --functions  split/functions.txt from split.py
  --labels     split/labels.txt from split.py
  --vfuncs     rtti/vfuncs.txt from rtti.py
  --classes    rtti/classes.txt from rtti.py

Outputs:
  <out>/RBP_2.21_FUNCTIONS.md             every function: section, address, size, evidence,
                                          confidence, C++ class/slot, known role, first instruction,
                                          called functions and UI strings it references
  <artifacts>/rbp-2.21-full-disassembly.md every instruction of every function (derivative)
  <artifacts>/rbp-2.21-key-xrefs.md        key strings -> functions that reference them

Accuracy rules used here:
  * an address is a function only if it lies in an executable section, is 4-byte aligned and
    is not the section end;
  * `verified` means the address is in .ARM.exidx, in an RTTI vtable, is a known documented
    start, or starts with a function prologue; `candidate` is everything else;
  * a C++ class/slot is printed only when rtti.py attributed that exact start to a vtable slot;
  * a "known role" is printed only for addresses documented in this repository or in the
    rbp-binary-internals / firmware-mods documentation for this exact binary; everything else
    is left blank rather than guessed;
  * strings are only attached when a real PC-relative literal load points at the string.

Usage:
  uv run --with capstone python3 tools/re/analyze_rbp.py \
      --rbp decomp/rbp.orig --functions decomp/split_all/functions.txt \
      --labels decomp/split_all/labels.txt --vfuncs decomp/rtti_all/vfuncs.txt \
      --classes decomp/rtti_all/classes.txt --out docs/re --artifacts /tmp/rbp-re
"""
import argparse
import bisect
import os
import re
import struct

from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM
from capstone.arm import ARM_OP_IMM, ARM_OP_MEM, ARM_REG_PC


# ----------------------------------------------------------------------------- documented roles
# Only starts that are functions. Each entry: address -> (short name, role, source).
# Sources: this repository's device/libxdjmod headers, and thomas-alrek/xdj-rx-tools docs
# (rbp-binary-internals, firmware-mods, key-codes, rbp-and-panel-protocol) for the same sha256.
KNOWN_FUNCTIONS = {
    0x284d48: ("Base::setBinaryData", "parses panel/sub-ucom binary frames (service modes)", "rbp-binary-internals"),
    0x282630: ("boot-key handler", "first-frame boot keys / factory reset / test-mode entry", "rbp-binary-internals"),
    0x23b5e8: ("ui::TestMode ctor", "test-mode constructor and config-switch handler", "rbp-binary-internals"),
    0x2404ac: ("ui::SwitchTestMode", "SW TEST page (switch/fader oracle)", "rbp-binary-internals"),
    0x21a4ac: ("ui::PanelComController ctor", "panel communication controller constructor", "rbp-binary-internals"),
    0x21a350: ("PanelComController slot 2", "standby flag / LED clear TX", "rbp-binary-internals"),
    0x26ae7c: ("center/mixer dispatcher", "panel center/mixer code dispatcher", "rbp-binary-internals"),
    0x2adfa0: ("encoder event ctor", "panel encoder event object", "rbp-binary-internals"),
    0x2a47c0: ("uif::IKeyManager::event", "every panel key event reaches this dispatcher", "rbp-binary-internals"),
    0x283dc4: ("jog decoder", "jog wheel (code 0x4306) decoder", "rbp-binary-internals"),
    0x282800: ("analog decoder", "EQ/TRIM/FADER/COLOR analog block", "rbp-binary-internals"),
    0x2adee8: ("continuous analog", "continuous analog block", "rbp-binary-internals"),
    0x2be28: ("GpioManager ctor", "GPIO object (dir, period, callback)", "rbp-binary-internals"),
    0x2bd6c: ("GPIO reader", "GPIO read/dispatch", "rbp-binary-internals"),
    0x2bc18: ("GPIO poll thread", "GPIO polling thread", "rbp-binary-internals"),
    0x2c058: ("GPIO set-direction", "GPIO direction setter", "rbp-binary-internals"),
    0x2c0fc: ("GPIO read-level", "GPIO level reader", "rbp-binary-internals"),
    0x65350: ("mixerengine::Engine ctor", "audio engine constructor", "rbp-binary-internals"),
    0x66688: ("mixerengine master", "master section (owns output GPIOs)", "rbp-binary-internals"),
    0x84e20: ("InputChannel setup", "input channel (ch, deckSrc, lineSrc, graph)", "rbp-binary-internals"),
    0x849e8: ("input channel helper", "channel strip construction", "rbp-binary-internals"),
    0x85e40: ("USB channel helper", "USB channel strip construction", "rbp-binary-internals"),
    0x80a74: ("Router", "routes a source index to a channel", "rbp-binary-internals"),
    0x80920: ("graph init", "audio graph initialisation", "rbp-binary-internals"),
    0x85d44: ("setChannelSource", "sets a channel's requested source", "rbp-binary-internals"),
    0x85a10: ("per-frame routing", "applies requested/applied routes per frame", "rbp-binary-internals"),
    0x83fcc: ("setChannelFader", "channel fader setter (gain + curve)", "rbp-binary-internals"),
    0x66bb8: ("setMasterVolume", "master volume setter", "rbp-binary-internals"),
    0x836dc: ("EQ setter", "channel EQ setter", "rbp-binary-internals"),
    0x83df8: ("level setter", "channel level setter", "rbp-binary-internals"),
    0x66c2c: ("crossfader setter", "crossfader setter", "rbp-binary-internals"),
    0x65028: ("on-air gate", "master on-air gate (fader/EQ/xfader)", "rbp-binary-internals"),
    0x75eb0: ("playengine::Player::render", "per-deck audio render (vtable slot 2)", "rtti + rbp-binary-internals"),
    0x43a2c: ("mixdown", "audio mixdown", "rbp-binary-internals"),
    0x506b0: ("top render", "top-level audio render", "rbp-binary-internals"),
    0x6ae30: ("playengine::Player::load", "loads a track into a player", "our analysis: 0x43b38 tail-calls it"),
    0x6b274: ("playengine::Player::jump", "jumps the playhead (samples), used by hot cue", "firmware-mods"),
    0x43b38: ("PlayEngine::load", "PlayEngine load wrapper -> Player::load", "our analysis"),
    0x50cc4: ("DjEngineIF::load", "C wrapper -> PlayEngine::load", "our analysis + log string"),
    0x54814: ("DjEngineIF::setActiveLoop", "C wrapper -> active-loop engine call", "our analysis + log string"),
    0x548d8: ("DjEngineIF::clearActiveLoop", "C wrapper -> clear active loop", "our analysis + log string"),
    0x54994: ("DjEngineIF::setAutoBeatLoop", "C wrapper -> auto beat loop", "our analysis + log string"),
    0x544f0: ("DjEngineIF::playHotCue", "C wrapper -> hot cue / loop trigger", "our analysis + log string"),
    0x1df378: ("BPM formatter A", "formats BPM text; references '%d bpm'", "our analysis: literal-pool refs"),
    0x1df814: ("BPM formatter B", "formats BPM text; references '%d.%01d bpm' and '%d bpm'", "our analysis: literal-pool refs"),
    0x1dfa8c: ("BPM formatter C", "formats BPM text; references both formats", "our analysis: literal-pool refs"),
    0x1e0df8: ("BPM/display routine", "BPM-related display routine; references '%d bpm'", "our analysis: literal-pool refs"),
    0x4b238: ("Pro DJ Link state names", "maps Link state codes to MASTER_ON_BPM etc.", "our analysis: literal-pool refs"),
    0x57744: ("DjEngineIF::setDigitalTrim", "C wrapper -> digital trim", "our analysis + log string"),
    0x63e58: ("digital trim target", "called by DjEngineIF::setDigitalTrim", "our analysis: tail-call"),
    0x59a38: ("DjEngineIF::setBoothVolume", "C wrapper -> booth volume", "our analysis + log string"),
    0xb3a68: ("gui_task", "main GUI task loop", "rbp-binary-internals"),
    0x12922c: ("gui per-frame", "draws one GUI frame", "rbp-binary-internals"),
    0x12aa24: ("gui init", "GUI initialisation", "rbp-binary-internals"),
    0x1caf58: ("waveform column", "draws one detail-waveform column", "rbp-binary-internals"),
    0x1cd0f8: ("waveform detail draw", "detail waveform draw entry", "rbp-binary-internals"),
    0x1f8518: ("waveform overview", "overview waveform draw entry", "rbp-binary-internals"),
    0x3dac8: ("reader factory", "creates file readers by suffix", "rbp-binary-internals"),
    0x401d8: ("suffix helper", "file-suffix classification helper", "rbp-binary-internals"),
    0x1f1ce4: ("folder classifier", "folder/browser item classifier", "rbp-binary-internals"),
    0x1a7544: ("WAV tag parser", "WAV metadata parser", "rbp-binary-internals"),
    0x1a6920: ("ID3 parser", "ID3 tag parser (TBPM etc.)", "rbp-binary-internals"),
    0x1a5f7c: ("image probe", "embedded artwork probe", "rbp-binary-internals"),
    0x139c4c: ("key DB name", "returns the key name from the rekordbox DB", "device/libxdjmod/xdjmod_ext.h"),
    0x105e84: ("key-to-ASCII", "converts a key name to ASCII", "device/libxdjmod/xdjmod_ext.h"),
    0x106e68: ("key index", "maps a key string to 1..24", "device/libxdjmod/xdjmod_ext.h"),
    0x1128c8: ("key sort build", "builds the key sort table", "device/libxdjmod/xdjmod_ext.h"),
    0x1134bc: ("key list build", "builds the browser key list", "device/libxdjmod/xdjmod_ext.h"),
}

# Documented instruction/data sites that are not function starts. Verified against the bytes.
KNOWN_SITES = {
    0x4621a4: ("UTILITY count", "u32 = 16 (Pioneer's 16 items)", "device/libxdjmod/xdjmod_core.h"),
    0x4621a8: ("UTILITY items", "start of the 0x34-byte item table", "device/libxdjmod/xdjmod_core.h"),
    0x664a8: ("MASTER LEVEL meter site", "vabs.f32 d17,d16 (word 0xf3f91720)", "device/libxdjmod/xdjmod_core.h"),
    0xb3aac: ("GUI fps site", "cmp r4,#49 (word 0xe3540031)", "device/libxdjmod/xdjmod_core.h"),
    0xb3ab0: ("GUI fps site 2", "bls (word 0x9a000008)", "device/libxdjmod/xdjmod_core.h"),
    0x59e84: ("meter code cave", "first word 0xe92d40f8", "device/libxdjmod/xdjmod_core.h"),
    0x59ea8: ("fps code cave", "first word 0xe8bd40f8", "device/libxdjmod/xdjmod_core.h"),
    0x68320: ("HP stereo gain", "float 7.4989419 (0x40eff755)", "device/libxdjmod/xdjmod_core.h"),
    0x37a3f8: ("HeadPhone vtable", "mixerengine::HeadPhone vtable", "device/libxdjmod/xdjmod_core.h"),
    0x462dd8: ("key name table", "24-key name pointer table", "device/libxdjmod/xdjmod_ext.h"),
    0x35db78: ("HC get-cue slot", "vtable slot patched by HOT CUE E-H", "device/libxdjmod/xdjmod_ext.h"),
    0x17ec92c: ("deck state", "per-deck state base (0x5c bytes per deck)", "device/libxdjmod/xdjmod_ext.h"),
    0x123cd78: ("cue surfaces", "per-deck cue surface pointers", "device/libxdjmod/xdjmod_ext.h"),
    0x18a4510: ("track length ms", "per-deck track length", "device/libxdjmod/xdjmod_ext.h"),
    0x10f0248: ("detail canvas", "detail-waveform canvas pointer", "device/libxdjmod/xdjmod_ext.h"),
    0x39e4c0: ("ON AIR DISPLAY label", "Pioneer UTILITY item 4 label", "device/libxdjmod/xdjmod.c"),
    0x41c1a8: ("BPM format", "'%d bpm'", "our analysis"),
    0x41c204: ("BPM format", "'%d.%01d bpm'", "our analysis"),
    0x39ff0c: ("active loop text", "'active loop, '", "our analysis"),
    0x37b82c: ("vinyl state", "'PLAY_FWD_VINYL_SP_ADJ'", "our analysis"),
    0x37b878: ("vinyl state", "'PLAY_REV_VINYL_SP_ADJ'", "our analysis"),
    0x4287d0: ("Link event file", "PIONEER/CONNECT/LINKEVENT_B.DAT", "our analysis"),
    0x3a24f0: ("re-analysis marker", "'DBC_ReAnalysisEnd'", "our analysis"),
}

# Candidate starts that are not functions: 0x284d44 is the literal/instruction word immediately before the
# documented Base::setBinaryData prologue at 0x284d48; it flows into that push and is not a function.
DROP_STARTS = {0x284d44}

KEY_TERMS = (
    'BPM', 'TEMPO', 'KEY', 'CAMELOT', 'PHASE', 'BEAT', 'THEME', 'COLOR', 'COLOUR', 'SKIN',
    'GATE', 'LOAD', 'LOOP', 'ANALY', 'GRID', 'LINK', 'STAGELINQ', 'ABLETON', 'OSC',
    'SCREEN', 'DIMMER', 'BRIGHT', 'LCD', 'SPLASH', 'LOGO', 'AUTO GAIN', 'REPLAYGAIN',
    'NORMALIZE', 'LOUD', 'SHIFT', 'PITCH', 'STEM', 'VOCAL', 'DRUM', 'SAMPLE', 'FILTER',
    'BROWSE', 'PLAYED', 'HISTORY', 'PLAYLIST', 'M3U', 'SAVER', 'SOUND', 'MASTER',
    'CHANNEL', 'MIXER', 'WAVEFORM', 'CUE', 'SYNC', 'DECK', 'TRACK', 'VINYL', 'BRAKE',
    'TRIM', 'GAIN', 'PRO DJ', 'NETWORK',
)


def elf_sections(data):
    shoff, = struct.unpack_from('<I', data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 0x2e)
    raw = [struct.unpack_from('<10I', data, shoff + i * shentsize) for i in range(shnum)]
    so = raw[shstrndx][4]
    out = {}
    for s in raw:
        name = data[so + s[0]:data.index(b'\0', so + s[0])].decode()
        out[name] = dict(name=name, type=s[1], flags=s[2], addr=s[3], off=s[4],
                         size=s[5], link=s[6], info=s[7], entsize=s[9])
    return out


def read_va(data, secs, va, n):
    for s in secs.values():
        if s['addr'] and s['type'] != 8 and s['addr'] <= va < s['addr'] + s['size']:
            return data[s['off'] + va - s['addr']:s['off'] + va - s['addr'] + n]
    return None


def collect_strings(blob, base):
    out = []
    i, n = 0, len(blob)
    while i < n:
        if 32 <= blob[i] < 127:
            j = i
            while j < n and (32 <= blob[j] < 127 or blob[j] == 9):
                j += 1
            if j - i >= 4 and (j == n or blob[j] == 0):
                out.append((base + i, base + j, blob[i:j].decode('latin-1')))
            i = j
        i += 1
    return out


def parse_classes(path):
    classes, cur = {}, None
    for line in open(path, encoding='utf-8', errors='replace'):
        m = re.match(r'^(\S+)\s+typeinfo\s+0x([0-9a-f]+)\s+\((\w+)\)\s*(?::\s*(.*))?$', line)
        if m:
            cur = m.group(1)
            classes[cur] = dict(typeinfo=int(m.group(2), 16), kind=m.group(3),
                                bases=(m.group(4) or '').strip(), vtables=[])
            continue
        m = re.match(r'^\s+vtable\s+0x([0-9a-f]+)\s+offset\s+(-?\d+):\s*(.*)$', line)
        if m and cur:
            slots = [int(x, 16) for x in m.group(3).split() if x.startswith('0x')]
            classes[cur]['vtables'].append((int(m.group(1), 16), int(m.group(2)), slots))
    return classes


def parse_vfuncs(path):
    out = {}
    for line in open(path, encoding='utf-8', errors='replace'):
        p = line.split()
        if len(p) >= 3 and p[0].startswith('0x'):
            out.setdefault(int(p[0], 16), []).append((p[1], int(p[2])))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--rbp', required=True)
    ap.add_argument('--functions', required=True)
    ap.add_argument('--labels', required=True)
    ap.add_argument('--vfuncs', required=True)
    ap.add_argument('--classes', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--artifacts', required=True)
    args = ap.parse_args()

    data = open(args.rbp, 'rb').read()
    secs = elf_sections(data)
    execs = {n: s for n, s in secs.items() if s['size'] and (s['flags'] & 4)}
    starts = {int(l.split()[0], 16) for l in open(args.functions) if l.strip() and l.split()[0].startswith('0x')}
    # A documented start that the splitter merged into its predecessor still belongs in the list.
    for a in KNOWN_FUNCTIONS:
        starts.add(a)
    starts -= DROP_STARTS
    # Keep only real code addresses, drop a section end used as a sentinel.
    def sec_of(va):
        for s in execs.values():
            if s['addr'] <= va < s['addr'] + s['size']:
                return s
        return None
    clean = set()
    for a in starts:
        s = sec_of(a)
        if s and a % 4 == 0 and a < s['addr'] + s['size']:
            clean.add(a)
    starts = sorted(clean)
    start_set = set(starts)

    labels = {}
    for l in open(args.labels):
        p = l.split()
        if len(p) >= 2 and p[0].startswith('0x'):
            labels.setdefault(int(p[0], 16), p[1])
    vfuncs = parse_vfuncs(args.vfuncs)
    classes = parse_classes(args.classes)
    vtable_slots = set()
    for c in classes.values():
        for _, _, slots in c['vtables']:
            for s in slots:
                if s not in (0, 1):
                    vtable_slots.add(s)

    # Evidence sets (used for confidence only; they never create a start).
    exidx = set()
    if '.ARM.exidx' in secs:
        s = secs['.ARM.exidx']
        for i in range(0, s['size'], 8):
            w0, w1 = struct.unpack_from('<II', data, s['off'] + i)
            here = s['addr'] + i
            off = w0 & 0x7fffffff
            if off & 0x40000000:
                off -= 0x80000000
            exidx.add((here + off) & 0xffffffff)
    md = Cs(CS_ARCH_ARM, CS_MODE_ARM)
    md.detail = True
    branches, literals = set(), set()
    for s in execs.values():
        code = data[s['off']:s['off'] + s['size']]
        for ins in md.disasm(code, s['addr']):
            if ins.mnemonic in ('b', 'bl') and ins.operands and ins.operands[0].type == ARM_OP_IMM:
                branches.add(ins.operands[0].imm)
            for op in ins.operands:
                if op.type == ARM_OP_MEM and op.mem.base == ARM_REG_PC:
                    lit = ins.address + 8 + op.mem.disp
                    raw = read_va(data, secs, lit, 4)
                    if raw:
                        v, = struct.unpack('<I', raw)
                        if sec_of(v):
                            literals.add(v)
    data_ptrs = set()
    for name in ('.rodata', '.data'):
        if name not in secs:
            continue
        s = secs[name]
        blob = data[s['off']:s['off'] + s['size']]
        for i in range(0, len(blob) - 3, 4):
            v, = struct.unpack_from('<I', blob, i)
            if sec_of(v):
                data_ptrs.add(v)

    strings = []
    for name in ('.rodata', '.data'):
        if name in secs:
            strings += collect_strings(data[secs[name]['off']:secs[name]['off'] + secs[name]['size']],
                                       secs[name]['addr'])
    strings.sort()
    sstarts = [s[0] for s in strings]

    def string_at(va):
        i = bisect.bisect_right(sstarts, va) - 1
        if 0 <= i < len(strings) and strings[i][0] <= va < strings[i][1]:
            return strings[i][2]
        return None

    # per-section neighbours for sizes (never let a function cross a section)
    bysec = {}
    for a in starts:
        bysec.setdefault(sec_of(a)['name'], []).append(a)
    size_of = {}
    for name, arr in bysec.items():
        arr.sort()
        end = execs[name]['addr'] + execs[name]['size']
        for i, a in enumerate(arr):
            size_of[a] = (arr[i + 1] if i + 1 < len(arr) else end) - a

    os.makedirs(args.out, exist_ok=True)
    os.makedirs(args.artifacts, exist_ok=True)
    index_path = os.path.join(args.out, 'RBP_2.21_FUNCTIONS.md')
    dis_path = os.path.join(args.artifacts, 'rbp-2.21-full-disassembly.md')
    xref = {}
    stats = {n: 0 for n in execs}
    verified = candidates = 0

    with open(index_path, 'w', encoding='utf-8') as ix, open(dis_path, 'w', encoding='utf-8') as dx:
        ix.write('# rbp 2.21 — complete function and address index\n\n')
        ix.write('Binary: XDJ-RX firmware 2.21 `rbp`, sha256 '
                 '`4f62aa71ef8c7246536e87950939cc081b1850b22502a3780851c20c35b18dd7`.\n\n')
        ix.write('Generated by `tools/re/analyze_rbp.py` from `split.py` + `rtti.py` output. '
                 'See `RBP_2.21_VALIDATION.md` for the checks. A blank Known role means the '
                 'role is **not proven** — it is not a guess.\n\n')
        ix.write('| # | Section | Address | Size | Confidence | Evidence | C++ class / slot | Known role | First instruction | Calls | Strings |\n')
        ix.write('|---:|---|---|---:|---|---|---|---|---|---:|---|\n')
        dx.write('# rbp 2.21 — full disassembly (derivative of the owner\'s firmware; do not publish)\n\n')
        dx.write('sha256 `4f62aa71ef8c7246536e87950939cc081b1850b22502a3780851c20c35b18dd7`.\n\n')

        for idx, start in enumerate(starts):
            s = sec_of(start)
            end = start + size_of[start]
            blob = data[s['off'] + start - s['addr']:s['off'] + end - s['addr']]
            insns = list(md.disasm(blob, start))
            calls, refs = [], []
            for ins in insns:
                if ins.mnemonic in ('bl', 'blx') and ins.operands:
                    op = ins.operands[0]
                    if op.type == ARM_OP_IMM and op.imm in start_set and op.imm not in calls:
                        calls.append(op.imm)
                for op in ins.operands:
                    if op.type == ARM_OP_MEM and op.mem.base == ARM_REG_PC:
                        raw = read_va(data, secs, ins.address + 8 + op.mem.disp, 4)
                        if raw:
                            v, = struct.unpack('<I', raw)
                            txt = string_at(v)
                            if txt and txt not in refs:
                                refs.append(txt)
            ev = []
            if start in exidx: ev.append('exidx')
            if start in vtable_slots: ev.append('vtable')
            if start in branches: ev.append('branch')
            if start in literals: ev.append('literal')
            if start in data_ptrs: ev.append('dataptr')
            if start in KNOWN_FUNCTIONS: ev.append('doc')
            pro = bool(insns) and (
                (insns[0].mnemonic in ('push', 'stmdb') and 'lr' in insns[0].op_str) or
                (insns[0].mnemonic == 'str' and 'lr' in insns[0].op_str and '[sp, #-4]' in insns[0].op_str))
            if pro: ev.append('prologue')
            if s['name'] == '.plt':
                conf = 'plt'
            elif s['name'] in ('.init', '.fini'):
                conf = 'runtime'
            elif start in exidx or start in vtable_slots or start in KNOWN_FUNCTIONS or pro:
                conf = 'verified'
            else:
                conf = 'candidate'
            if conf in ('verified', 'plt', 'runtime'):
                verified += 1
            else:
                candidates += 1
            stats[s['name']] = stats.get(s['name'], 0) + 1
            cls = ''
            if start in vfuncs:
                cls = ', '.join(f'{c}#{k}' for c, k in vfuncs[start][:4])
            known = KNOWN_FUNCTIONS.get(start)
            role = ''
            if known:
                role = f'{known[0]} — {known[1]} [{known[2]}]'
            first = (insns[0].mnemonic + (' ' + insns[0].op_str if insns[0].op_str else '')) if insns else '(no instruction)'
            calltxt = ' '.join(f'0x{c:x}' for c in calls[:6]) + (' …' if len(calls) > 6 else '')
            strtxt = ' | '.join(x.replace('|', '/')[:64] for x in refs[:3])
            ix.write(f'| {idx + 1} | {s["name"]} | `0x{start:x}` | {size_of[start]} | {conf} | '
                     f'{",".join(ev) or "—"} | {cls} | {role} | `{first}` | {len(calls)} | {strtxt} |\n')
            for txt in refs:
                u = txt.upper()
                for t in KEY_TERMS:
                    if t in u:
                        xref.setdefault(t, set()).add((start, txt))
            dx.write(f'\n## 0x{start:x} ({size_of[start]} B, {s["name"]})' +
                     (f' — {cls}' if cls else '') + (f' — {known[0]}' if known else '') + '\n\n```asm\n')
            for ins in insns:
                dx.write(f'0x{ins.address:08x}: {ins.mnemonic:8s} {ins.op_str}\n')
            dx.write('```\n')

    terms_path = os.path.join(args.artifacts, 'rbp-2.21-key-xrefs.md')
    with open(terms_path, 'w', encoding='utf-8') as tf:
        tf.write('# rbp 2.21 — key strings and the functions that reference them\n\n')
        tf.write('Derived from the owner\'s firmware; keep out of public repositories.\n\n')
        for t in sorted(xref):
            tf.write(f'## {t}\n\n')
            for addr, txt in sorted(xref[t]):
                tf.write(f'- `0x{addr:x}` — {txt}\n')
            tf.write('\n')

    print(f'functions: {len(starts)} (verified/plt/runtime {verified}, candidate {candidates})')
    print('per section:', ', '.join(f'{k}={v}' for k, v in sorted(stats.items())))
    print(f'wrote {index_path}')
    print(f'wrote {dis_path}')
    print(f'wrote {terms_path}')


if __name__ == '__main__':
    main()
