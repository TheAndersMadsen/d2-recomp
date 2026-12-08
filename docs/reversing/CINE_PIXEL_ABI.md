# Exact 1.14b Bink format-2 pixel packing

For the bounded Glide path, **effective flags `2` produce bytes B, G, R, 0**
(increasing addresses), or little-endian word `0x00RRGGBB`. The fourth byte is
written as zero; it is neither preserved destination alpha nor opaque 255.
This resolves the unscaled pixel-packing gate left by
[CINE_FRAME_ABI.md](CINE_FRAME_ABI.md). It establishes no renderer, playback,
GPU blending contract or production support.

The qualification “effective” matters. Copy merges its flags with object +0x20
masked by `0x70030000`. Bit `0x10000` changes output to **R, G, B, 0**
(`0x00BBGGRR`); bit `0x20000` selects grayscale with equal first three bytes
and zero fourth byte. Therefore the game's literal copy argument `2` alone
does not prove BGR output for every inherited movie flag. In particular,
`0x10000` is an output-channel swap, not merely a different input plane order.

Facts: [cine_pixels_verified.json](../../metadata/abi/cine_pixels_verified.json).
Borrowed source ownership, guest object prefix, frame sequencing and wait
polarity remain as specified by [CINE_ABI.md](CINE_ABI.md) and CINE_FRAME_ABI.
No previous evidence file, lifecycle binding, runtime or ABI catalogue changed.

## Exact evidence and method

Frozen inputs are the local 1.14b PC pair, identified by SHA256:

- `Game.exe`, 3,590,120 bytes, file version `1.14.1.68`:
  `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- `binkw32.dll`, 200,704 bytes, file version `3.0.0.0`:
  `3cd2c70b7245d5d358a5d7d36c8ec68195818a3197cf02d72debeb6f7cd4f273`.

Private evidence is under `build/w25-bink-packing/audit-qmjrzpts/`; binary
interval hashes are in the facts JSON. Fresh LLVM disassembly and a stdlib PE
reader independently check identities, bindings, descriptor entries and actual
operands. No SDK header, guessed format enumeration, web source, Ghidra session
or decompiler output is used as authority.

The existing Unicorn 2.1.4 package was copied privately and hashed, including
its native library. The replay executes original x86 initializer and blitter
instructions on authored planes. It never enters the decoder, game, Windows
imports, or full CopyToBuffer lifecycle. Only CPUID and RDTSC responses are
supplied by the harness; converter code is not replaced or patched. The
original CPUID availability check and MMX selector run with two authored CPU
feature responses. The RDTSC-available global is preset to bypass its Win32
SEH availability probe; alignment timing receives deterministic counter values.
These are controlled emulation results, not execution on a real Windows CPU
or an attestation of all host dependencies.

The harness enforces a 300,000-instruction bound per call, an executable-address
allowlist, no guest writes to code or source planes, and the actual stdcall
stack cleanup. Each call checks the entire 64 KiB destination, including row
padding and surrounding poison guards. Inputs use a 16x16 luma plane followed
by 8x8 V and U planes, source pitch 16; this is the recovered internal blitter
fixture layout, not a required host decoder API layout.

## CPU and edge dispatch

Exported `_YUV_blit_32bpp@48` at `0x1000bea0` forwards to `0x1000bef0` with
four-byte descriptor `0x1002da88`. Selector `0x1000c2d0` installs the following
unscaled functions. “Even/odd” refers to source x after any selected prefix.

| Operation | Scalar | MMX |
| --- | --- | --- |
| Color bulk, even source x | `0x100131e0` | `0x10012cb0` |
| Color bulk, odd source x | `0x10013500` | `0x10012f00` |
| Color single row | `0x1000bcb0` | same scalar helper |
| Color two-row prefix/tail | `0x1000bd80` | same scalar helper |
| Grayscale bulk | `0x10017a50` | `0x10017900` |
| Grayscale single row | `0x1000b500` | same scalar helper |
| Grayscale two-row prefix/tail | `0x1000b550` | same scalar helper |

Initializer `_YUV_init@4` at `0x1000ab20` calls CPU probe `0x100112f0` and
stores its result at `0x1002f680`. The probe toggles EFLAGS.ID to determine
CPUID availability, then checks leaf 1 EDX bit 23 (MMX). The selector uses MMX
when that global is nonzero and effective bit `0x40000` is clear; otherwise it
uses scalar functions. There is no SSE-specific branch in this selector.
Bit `0x40000` is an explicit copy/blitter override, not an inherited bit in
the reviewed object mask.

Bulk pointers are stored at `0x10036340` and `0x10036b5c`; single-row and
prefix/tail pointers at `0x10038f7c` and `0x1003abb0`. Odd first/final rows and
short runs can execute scalar helpers even when MMX is selected. Alignment
prefix selection also uses RDTSC tuning state. CPU eligibility, destination
alignment and the function that actually writes a particular pixel are thus
separate observations; the replay checks selected pointers and executed entries.

The scalar packing combines three bounded channel values into bits 0–23.
The MMX packing zero-extends channel lanes before placing them into those same
bits. Neither includes an alpha source. Bit `0x10000` changes both conversion
table placement and internal chroma pointer selection, producing an output
red/blue swap while retaining the fixture's source layout. Grayscale ignores
chroma and constructs three equal channels. These independent static dataflows
agree with the controlled replay.

## Controlled results and negative controls

The retained suite contains **550 cases / 11,880 pixels**, spanning two CPU
feature responses, effective flags `2`, `0x10002`, `0x20002`, `0x30002`, and
`0x40002`, five size/crop/alignment shapes, ten constant YUV vectors, and a
spatially varying luma/chroma fixture. It covers all ten distinct converter
entries in the table, both bulk source parities, single rows, prefixes and tails.
Two poison patterns distinguish zero-fill from destination preservation.

Color output is compared with independently authored integer arithmetic from
separately inspected initializer constants. Channel-distinguishing inputs vary
U alone and V alone in both directions and include a vector with all three
output channels different. Five wrong channel permutations, opaque alpha,
preserved alpha, swapped input chroma, and misinterpreting bit `0x10000` as
only an input-plane swap are explicitly rejected. Neutral-gray-only tests
would not establish channel order; these tests do.

Grayscale checks require equal channels and zero padding and admit the two
independently derived scalar/MMX luma formulas. The suite found a concrete
numeric distinction: at neutral luma 235, scalar grayscale produces 255 while
MMX bulk grayscale produces 254. Scalar edge helpers can coexist with MMX bulk
within a call. The color and grayscale conversion paths also need not have
identical rounding. **Packing and zero padding are verified; universal numeric
parity is not.** No exhaustive all-byte colorimetry claim follows from the corpus.

## Scaling remains separate

Only mode zero under mask `0x70000000` is replayed. Static branches identify:

- `0x10000000`: scratch/row-expansion path; prior open evidence doubles height.
- `0x20000000`: doubled destination pitch in the wrapper.
- `0x30000000`: horizontal-expansion converter family; prior open doubles width.
- `0x40000000`: scratch/row expansion plus horizontal-expansion family; prior
  open doubles both dimensions.
- `0x50000000`: horizontal-expansion family plus doubled destination pitch.
- `0x60000000`: halves source y, copy height and source height and doubles
  source and destination pitches before conversion.
- `0x70000000`: no special case among those compared in this wrapper/selector;
  complete meaning remains unestablished.

These are branch observations, not supported modes. Allocation, crop and odd
edge behavior, scaling parity, negative pitch and masked copies were not
executed or approved. Even mode zero is evidence for a future implementation,
not an activated runtime capability.

## Integration handoff and verification

The current w23 lifecycle outbox reports its isolated package ready, with real
media successful guest open still blocked on truthful total-frame and inherited
dimension metadata. This work does not resolve those decoder API gaps, sound,
timing, destination capacity/lifetime or presentation. A renderer must validate
effective flags and mapped extent and deliberately handle the zero padding;
passing it to an alpha-enabled host surface without a verified presentation
policy is not justified. No production import registration is requested.

Run from the repository root:

```
nice -n 10 build/venv/bin/python -B build/w25-bink-packing/verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

The private verifier pins inputs, tool/package and replay artifacts, raw binary
intervals, descriptor entries and instruction anchors, then repeats the bounded
original-code suite into a unique output directory. The successful verification
is retained at `build/w25-bink-packing/verify-8itv714k/result.txt`. The ignored verifier is
available in this workspace, not part of the tracked package. No installation,
git write, delegation, compiler, aggregate build, canonical output, boot or
playback run is part of this evidence. Shared aggregate green is not asserted.
