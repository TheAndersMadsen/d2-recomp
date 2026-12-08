# w18-decoder-mismatch outbox

### TO root — DC6 oracle flip limitation, no DCC repair needed (2026-10-07)

What: The retained single rc2 is `d2data.mpq` member
`data\global\items\inv1x1.DC6`, not DCC. No native decoder change requested.
Preserve `runtime/src/dc6.c:d2r_dc6_decode_frame` top-down handling for flipped=1.

Why: Both historical executable and frozen-current runner reproduce rc2.
Private diagnostic compares all 50 frames: 39,200 pixels, 20,452 direct differences,
zero differences after row reversal. Abyss `DC6Frame__Decode` ignores flipped.
GCC/Clang warning-clean native authored tests, including test_flipped, pass.
Exact evidence/commands: status/w18-decoder-mismatch.md and
`build/w18-decoder-mismatch/{analysis.log,all-frames.log}`.

Proposal for a separately scoped follow-up in `tools/xcheck/abyss_xcheck.c:dc6_check`
and `tests/xcheck/`: classify the upstream flipped-frame capability gap explicitly
as runner exit 4, never success. Validate native decode before returning unsupported
so a native decode error remains rc2; ensure cleanup of both decoder objects and
pixel buffers on each path. Use an authored asymmetric 2x3 or 4x3 fixture with
flipped=0/1 variants. Assert unflipped comparison passes, flipped comparison is
unsupported (not pass), and malformed native data remains failure. Keep a raw
pixel mismatch diagnostic available. Do not patch upstream source or automatically
reverse oracle output and claim an independent orientation check. Arbitrary DC6
pointer-table layouts need a separate capability decision; no sweep is proposed.

No shared source/classification change made here, following the task's requirement
to produce a proposal when the mismatch belongs to another decoder. Historical
summary remains unchanged. w18-dc6-fixtures may cite this bounded result but should
not describe its native synthetic suite as proving full real-corpus equivalence.

Blocking: no — diagnosis complete; current D2.LNG boot blocker is unrelated.
