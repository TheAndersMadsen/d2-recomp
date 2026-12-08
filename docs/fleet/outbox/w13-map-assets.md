# w13-map-assets outbox

### TO root — DS1 v18 act field semantics; no code change needed here  (2026-10-07)
What: policy decision on the DS1 `act` dword for version >= 8 (observed
v18): references disagree whether the stored value is 0-based or 1-based
for v18 files. `build/assets/map/townN1.ds1` (Act I town) stores act=0.
Why: `runtime/src/ds1.c` deliberately stores the raw value (`d.act`) and
applies no mapping; whatever consumer policy is chosen lives above this
package. Evidence: private smoke
`build/w13-map-assets/ds1_test_gcc build/assets/map/townN1.ds1` ->
`version 18, 57x41 act=0 ... layerhash=63df7e45` (deterministic, reruns
byte-identical). Documented in docs/reversing/MAP_ASSETS.md "Known open
questions". Alternative: root may prefer the parser to normalize; that
would be a one-line policy change in my files on request.
Blocking: no
