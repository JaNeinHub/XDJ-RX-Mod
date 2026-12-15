# rbp 2.21 — validation of the function/address report

- Binary: XDJ-RX 2.21 `rbp`, sha256 `4f62aa71ef8c7246536e87950939cc081b1850b22502a3780851c20c35b18dd7`.
- Size: 4623728 bytes.
- Source: official `XDJ-RX_v221.zip`, unpacked with the AES key from Pioneer's GPL 1.50 release.

## Executable sections

| Section | Address | Size | End |
|---|---:|---:|---:|
| .fini | `0x35af40` | `0x8` | `0x35af48` |
| .init | `0xd918` | `0xc` | `0xd924` |
| .plt | `0xd924` | `0x1478` | `0xed9c` |
| .text | `0xeda0` | `0x34c1a0` | `0x35af40` |

## Function list checks

- Unique starts: 14796
- Aligned to 4 bytes: True
- Inside an executable section: True
- Not at a section end: True
- .ARM.exidx entries: 5107
- RTTI vtable slots (unique, in code): 3303
- Verified/plt/runtime: 11176; candidates: 3620

Per section: .fini=1, .init=1, .plt=436, .text=14358

## Known bytes (documented sites)

| Address | Expected | Found | Result |
|---|---:|---:|---|
| `0x664a8` | `0xf3f91720` | `0xf3f91720` | OK |
| `0xb3aac` | `0xe3540031` | `0xe3540031` | OK |
| `0xb3ab0` | `0x9a000008` | `0x9a000008` | OK |
| `0x4621a4` | `0x00000010` | `0x00000010` | OK |
| `0x2a47c0` | `0xe92d4ff0` | `0xe92d4ff0` | OK |
| `0x4b238` | `0xe5903000` | `0xe5903000` | OK |
| `0x1df378` | `0xe352000d` | `0xe352000d` | OK |
| `0x1df814` | `0xe6ef2072` | `0xe6ef2072` | OK |
| `0x54814` | `0xe92d41f0` | `0xe92d41f0` | OK |
| `0x50cc4` | `0xe92d41f0` | `0xe92d41f0` | OK |
| `0x43b38` | `0xe92d4070` | `0xe92d4070` | OK |
| `0x6ae30` | `0xe92d47f0` | `0xe92d47f0` | OK |
| `0x6b274` | `0xe92d4070` | `0xe92d4070` | OK |
| `0x57744` | `0xe92d40f8` | `0xe92d40f8` | OK |
| `0x66bb8` | `0xeef67a00` | `0xeef67a00` | OK |
| `0x284d48` | `0xe92d45f0` | `0xe92d45f0` | OK |

## RTTI

- Vtable slots that resolve to a listed function start: 3303 / 3303.
- Missing: 0

## Repeatability

- The source set is a sorted set. Two independent passes produced the same 14796 starts and the same binary sha256.

## Limitations

- Static analysis only. `split.py` takes starts from `.ARM.exidx`, calls, prologues and pointer tables; a leaf function reachable only through an unusual pointer could still be missing.
- A blank/absent class is not a claim: only RTTI-attributed virtual functions carry a class/slot here.
- Roles are documented separately in `RBP_2.21_FEATURES.md`; unproven roles are not guessed.
