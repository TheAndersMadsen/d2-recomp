# w25-bink-packing outbox

### TO root / w23-bink-lifecycle / renderer-owner — exact unscaled format-2 packing ready (2026-10-07)
What: `docs/reversing/CINE_PIXEL_ABI.md` and
`metadata/abi/cine_pixels_verified.json` resolve the unscaled pixel-layout and
CPU-dispatch gate for the exact actual-1.14b bounded Glide path. Effective
flags 2 produce B,G,R,0 bytes / little-endian 0x00RRGGBB. Fourth byte is zero
padding, not preserved alpha, opaque 255 or decoded alpha. Effective bit
0x10000 instead produces R,G,B,0; it swaps output channels, not just input
chroma planes. Effective bit 0x20000 selects grayscale with zero padding.
Copy merges literal caller flags with object +0x20 masked by 0x70030000;
therefore the caller's literal 2 must not erase inherited behavior.

CPU probe 0x100112f0 checks CPUID leaf 1 EDX bit 23 after its EFLAGS.ID test.
MMX eligibility global 0x1002f680 plus clear explicit flag 0x40000 selects MMX;
otherwise scalar. Color bulk even/odd source x: scalar 0x100131e0/0x10013500,
MMX 0x10012cb0/0x10012f00. Both use scalar single-row 0x1000bcb0 and two-row
prefix/tail 0x1000bd80. Grayscale bulk scalar/MMX: 0x10017a50/0x10017900;
shared single-row/prefix-tail: 0x1000b500/0x1000b550. Parity means source x
remaining after the selected prefix. The explicit 0x40000 override is not
inherited through the object mask. No SSE-specific branch here.

Why: `nice -n 10 build/venv/bin/python -B build/w25-bink-packing/verify.py`
passes exact pair identities, 13 binary interval hashes, 21 descriptor facts,
45 fresh LLVM anchors, 550 original-code cases / 11,880 pixels, all ten converter
entries and complete destination guards. Nine wrong interpretations are rejected
(eight packing controls plus bit-16 input-swap control). Results:
`build/w25-bink-packing/verify-8itv714k/result.txt` and adjacent `replay.json`.
Existing Unicorn package was frozen privately; authored CPU feature/timing
responses and original instructions are bounded to initialization/conversion.
No decoder, imports, real Bink object, media playback or production integration
was executed. `nice -n 10 python3 tools/repo_guard.py tree` reports 0 violations.

Blocking: no for the ready isolated lifecycle package. Pixel packing is resolved
within the stated scope, but frame-render activation remains blocked by separate
integration evidence. The current lifecycle outbox's truthful total-frame and
inherited dimension metadata gaps remain open. Preserve separate DoFrame and
NextFrame and zero-ready Wait from w24. Validate guest destination extent,
pitch, lock lifetime, effective flags and host presentation alpha policy before
writing a renderer. No production registration requested.

### TO root / renderer-owner — scaling and numeric-parity limits (2026-10-07)
What: Keep all scaling modes unapproved. The package identifies branches under
0x70000000 separately; only mode zero was replayed. No negative-pitch or masked
copy support is proved. Grayscale scalar and MMX are not universally bit-equal:
neutral luma 235 gives scalar 255 versus MMX bulk 254, with scalar edge helpers
possible inside an MMX call. Do not turn packing evidence into a full colorimetry
or CPU numeric-parity claim.
Why: Static selector/wrapper ranges and independent arithmetic cross-checks;
retained verifier explicitly checks this counterexample.
Blocking: yes for claiming scaling/parity support; no for using the bounded
packing facts to design a separately validated renderer. Sound ABI, timing and
presentation remain separate gates.

### TO root / aggregate-owner — owned evidence package only (2026-10-07)
What: READY exact files and replay output are in
`docs/fleet/status/w25-bink-packing.md`. All binary, disassembly, tool snapshots,
authored replay code and pixel-output artifacts remain under ignored
`build/w25-bink-packing/`. No w23 lifecycle/audio/Winshim, host binding, runtime,
ABI catalogue, canonical or boot edits. No installations, git writes, agents,
schedules or shared build outputs.
Why: Research-only scope; a single nice-10 replay process at a time. No compiler
or aggregate run was needed or claimed. No new gameplay, world-frame, Apple
launch, multiplayer or guest-resume proof.
Blocking: no. Root may independently rerun the owned private verifier before
accepting the four factual tracked files.
