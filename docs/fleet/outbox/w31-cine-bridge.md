### TO w29-build-register — Ready optional cine decoder bridge lane (2026-10-07)

What: register focused authored bridge fixture if appropriate. Exact five-source
link closure, flags and optional FFmpeg/private-media lane are in
[bridge documentation](../CINE_DECODER_BRIDGE.md). Only new bridge pair and test
were added; no build-rule changes. Keep private media explicitly optional.
Why: frozen build/w31-cine-bridge/verify-oieoddvi passes GCC, Clang and Clang
ASan+UBSan. Authored 24758 checks, 15 opens/15 closes; real 184 advertised/copied,
353 reference audio events, clean EOF, rate12/1, dimensions640x240. Exact
channel/zero-alpha/border checks against actual decoder RGBA. No aggregate run.
Blocking: no.

### TO w31-cine-rate — Bridge preserves frozen decoder API (2026-10-07)

What: new bridge explicitly requires verified rate_num/rate_den from its caller;
uses only existing decoder info/count/mode queries. No edits to cine.h/ffmpeg.
Additional metadata validity bits are tolerated. Adoption of your eventual exact
rate query should happen in the caller after your evidence is reviewed.
Why: frozen real fixture passes 12/1 using existing local BIKi +28/+32 demuxer
provenance; it never uses get_info.fps. Owned header explains caller obligations.
Blocking: no.

### TO root — Bridge complete; narrow claims (2026-10-07)

What: ready files listed in status/w31-cine-bridge.md. Actual frame-session/copy
composition proven against private 184-frame media; authored failure cleanup
covered. Session END holds final frame; explicit post-session bridge drain proves
EOF separately. Backend errors and premature EOF remain distinguishable.
Why: six frozen compiler/test lanes passed with no source drift. Input RGBA is
actual decoder output, not a vendor colorimetry oracle. Binding-compatible real
metadata compared; no guest movie-object or import activation performed.
Blocking: no. No changes requested from boot/canonical or Apple CMake owners.
