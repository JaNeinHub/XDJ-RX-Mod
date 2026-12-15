# rbp 2.21 — reverse-engineering reports (XDJ-RX)

This folder contains a **complete static map** of the XDJ-RX main application `rbp` from the
official firmware **2.21**:

- binary: `pioneer/pioneer/rbp` inside `XDJRX.UPD` from `XDJ-RX_v221.zip`
- SHA-256: `4f62aa71ef8c7246536e87950939cc081b1850b22502a3780851c20c35b18dd7`
- size: 4 623 728 bytes
- 14 796 unique function starts (`.init`, `.plt`, `.text`, `.fini`)
- 497 RTTI classes, 693 vtables, 3 303 virtual functions
- 3 948 ASCII strings with addresses
- full instruction-by-instruction disassembly of every function

## ⚠️ Provenance

`rbp`, its strings and this disassembly are **Pioneer DJ / AlphaTheta** material. They are derived
from the owner's own legal firmware copy and are here only for interoperability work on that unit.
Do **not** publish this folder, the firmware or the disassembly as part of a public repository, and
never redistribute the firmware. The mod code itself remains GPL-3.0.

## Files

| File | What it is |
|---|---|
| [`RBP_2.21_FEATURES.md`](RBP_2.21_FEATURES.md) | **start here** — subsystem map, feature-by-feature verdicts, exact addresses |
| [`RBP_2.21_FUNCTIONS.md`](RBP_2.21_FUNCTIONS.md) | every function: section, VA, size, evidence, confidence, RTTI class/slot, documented role, first instruction, calls, strings |
| [`RBP_2.21_ALL_FUNCTION_ADDRESSES.md`](RBP_2.21_ALL_FUNCTION_ADDRESSES.md) | compact list of the same 14 796 addresses |
| [`RBP_2.21_FULL_DISASSEMBLY.md`](RBP_2.21_FULL_DISASSEMBLY.md) | full disassembly (≈27 MB) |
| [`RBP_2.21_CLASSES.md`](RBP_2.21_CLASSES.md) | RTTI classes, vtables and their slots |
| [`RBP_2.21_STRINGS.md`](RBP_2.21_STRINGS.md) | ASCII strings in `.rodata`/`.data` with VAs |
| [`RBP_2.21_KEY_XREFS.md`](RBP_2.21_KEY_XREFS.md) | key strings (BPM, LOOP, LINK, SCREEN, …) and the functions that reference them |
| [`RBP_2.21_VALIDATION.md`](RBP_2.21_VALIDATION.md) | SHA, section layout, counts, known-byte checks, RTTI resolution |

`RBP_2.21_FUNCTIONS.md` is the source of truth for the function list. The other tables are either
filtered from it or add evidence (classes, strings, xrefs).

## How to read the function table

- **Section** — `.text`, `.plt`, `.init`, `.fini`.
- **Address** — virtual address in `rbp` (not a file offset; `.text` file offset = VA − 0x8000).
- **Size** — to the next start in the same section, never across a section boundary.
- **Confidence** — `verified` (.ARM.exidx / RTTI vtable / documented / prologue with LR),
  `plt` (PLT stub), `runtime` (.init/.fini), `candidate` (none of those).
- **Evidence** — `exidx`, `vtable`, `branch`, `literal`, `dataptr`, `doc`, `prologue`.
- **C++ class / slot** — only from RTTI; e.g. `playengine::Player#2`.
- **Known role** — only for roles proven by this repository or by the `xdj-rx-tools` documentation
  for this exact binary. **A blank means "not proven", not a guess.**
- **Calls** — direct `bl` targets that are also in the function list (max 6 shown).
- **Strings** — strings reached by a real `ldr rX, [pc, #…]` literal load (max 3 shown).

`candidate` rows are kept because they may be real leaf functions without `.ARM.exidx` or a
prologue. Before hooking one, check its disassembly and callers.

## Reproduce it

These steps need your own firmware and the `thomas-alrek/xdj-rx-tools` checkout. Nothing Pioneer
is written into this repository.

```sh
# key from Pioneer's published GPL 1.50 release
uv run tools/fetch_key.py

# unpack the official update
crates/xdj-fw/target/release/xdj fw unpack build/XDJ-RX_v221.zip build/unpacked
sha256sum build/unpacked/pioneer/pioneer/rbp
# must be 4f62aa71ef8c7246536e87950939cc081b1850b22502a3780851c20c35b18dd7

# functions + RTTI
cd decomp
python3 ../tools/decomp/split.py rbp.orig fstarts_all.txt split_all
python3 ../tools/decomp/rtti.py rbp.orig split_all/functions.txt rtti_all

# reports (this repository's helper)
uv run --with capstone python3 tools/re/analyze_rbp.py \
  --rbp decomp/rbp.orig --functions decomp/split_all/functions.txt \
  --labels decomp/split_all/labels.txt --vfuncs decomp/rtti_all/vfuncs.txt \
  --classes decomp/rtti_all/classes.txt --out docs/re --artifacts "$CEZ_ARTIFACTS_DIR"
```

## Accuracy notes

- The binary SHA-256 is checked, so these addresses belong to **2.21**, not to another release.
- Every RTTI vtable slot (3 303) resolves to an address on the list.
- Documented instruction sites (`0x664a8`, `0xb3aac`, `0x4621a4`, `0x2a47c0`, `0x54814`, …) were
  checked byte-for-byte; see `RBP_2.21_VALIDATION.md`.
- A function list is a static-analysis result: a leaf function reachable only through an unusual
  pointer could still be missed, and `candidate` entries can include false positives. The
  disassembly is the ground truth for any individual address.
- No semantic role is invented. If you need a role that is blank, read the disassembly and add it
  with a source.

## Licence

The analysis is for interoperability on hardware you own. `rbp`/firmware remain Pioneer DJ /
AlphaTheta property. The mod source is GPL-3.0. The RE tooling from `xdj-rx-tools` is
GPL-2.0-or-later and is used as a tool, not copied into the mod.
