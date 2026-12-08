# w25-bink-packing status

STATUS: done for exact bounded unscaled pixel packing and CPU dispatch.
Scaling support, full numeric parity and renderer/playback integration are not
claimed. Successor to completed w24-bink-frames, using independent binary and
controlled original-code evidence. Current w23 lifecycle READY outbox read;
its truthful decoder metadata and successful real-media guest-open gates remain.

READY TO COMMIT — exact owned files:

- `docs/reversing/CINE_PIXEL_ABI.md`
- `metadata/abi/cine_pixels_verified.json`
- `docs/fleet/status/w25-bink-packing.md`
- `docs/fleet/outbox/w25-bink-packing.md`

Findings: effective flags 2 produce B,G,R,0; inherited 0x10000 changes to
R,G,B,0; 0x20000 selects grayscale. Fourth byte is zero padding, not opaque
or preserved alpha. Exact scalar/MMX bulk and scalar edge dispatch resolved.
CPUID leaf 1 EDX bit 23 determines MMX availability; explicit 0x40000 disables
MMX. Grayscale scalar/MMX luma differs at a verified boundary; universal numeric
parity is deliberately not asserted. Scaling branches identified separately,
with none runtime-approved. No production registration or playback claim.

VERIFY (repository root; private verifier available in this shared workspace):

```
nice -n 10 build/venv/bin/python -B build/w25-bink-packing/verify.py
```

Actual output:

```
PASS 52 private/fact artifact hashes and 2 host-tool hashes
PASS 2 exact binary identities, sizes, versions and preferred bases
PASS 13 raw-binary interval hashes
PASS 3 exports, game Copy IAT/call, format-2 jump target and 21 descriptor facts
PASS 45 fresh LLVM operand/dispatch/packing/scaling anchors
PASS 550 original-code cases / 11880 pixels; exact color arithmetic, bounded grayscale formulas and full destination guards
PASS 10 converter entries reached; scalar/MMX selection, override, odd starts, edge rows and tails
PASS 8 wrong packing controls plus bit-16 input-swap misinterpretation rejected
PASS scalar/MMX grayscale numerical difference retained; no universal parity claim
BOUNDED EMULATION ONLY: no decode, imports, scaling replay, production registration, aggregate, boot or playback
OUTPUT build/w25-bink-packing/verify-8itv714k/result.txt
```

```
nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Private evidence: `build/w25-bink-packing/audit-qmjrzpts/`, frozen existing
Unicorn 2.1.4 package under `frozen-tools/`, hashes in `manifest.json`.
Executable and private package hashes are pinned; this is not complete native
host dependency attestation. Initial successful suite:
`build/w25-bink-packing/replay-h1rr2mj9/replay.json`.
Failed exploratory attempts remain private: emulator segment setup was fixed,
and the initial uniform grayscale oracle correctly exposed scalar/MMX rounding
as a false parity assumption. The final suite preserves the difference.

No installs, git writes, nested agents, schedules, Ghidra, compiler, aggregate,
canonical build, boot or playback runs. Only owned files and private build paths
written. One nice-10 replay at a time; all output directories unique. Shared
aggregate green is not asserted for this evidence-only package.

PROPOSALS: Renderer owner should use effective flags, explicit zero-padding
presentation policy, checked guest destination extents and the separate w24
frame/wait operations. Keep unsupported modes rejected. Lifecycle's total-frame
and inherited dimension metadata need separately owned API/evidence work.
Details published through own outbox; no peer files edited.

NEXT: Separately validate a renderer destination fixture and backend frame/timing
contract using these packing facts, then address scaling/sound before production
activation. No new world-frame or other gameplay milestone is established.
