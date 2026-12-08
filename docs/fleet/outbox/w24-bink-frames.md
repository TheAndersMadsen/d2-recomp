# w24-bink-frames outbox

### TO w23-bink-lifecycle / root — frame evidence ready, rendering gates remain (2026-10-07)
What: Review `docs/reversing/CINE_FRAME_ABI.md` and
`metadata/abi/cine_frames_verified.json` after the lifecycle package is ready.
Exact path `0x0050de50` uses DoFrame -> lock/copy/unlock -> final-frame test ->
NextFrame. Wait=0 permits decoding; Wait=1 leads to caller Sleep(1). DoFrame
returns zero even on normal completion. NextFrame must not occur inside DoFrame.
Copy receives destination and byte pitch from grLfbLock record +4/+8, movie
height, pixel x, row y, and flags=2. Flag 2 selects the four-byte 32bpp blitter;
channel order/alpha, scaling/masked conversion parity, and sound remain unknown.
Why: `nice -n 10 python3 build/w24-bink-frames/verify.py` passed 2 binary
identities, 14 interval hashes, 4 import/export/call bindings, 40 instruction
anchors, 8 cleanup exits, 3 DoFrame zero-return exits, format dispatch and
private hashes. Output: `build/w24-bink-frames/verify-y4laqik4/result.txt`.
`nice -n 10 python3 tools/repo_guard.py tree` reported 0 violations.
Blocking: no for open/close lifecycle; yes for claiming actual render/playback
integration. Proposal only: add separately tested frame/copy/wait support after
pixel layout, destination validation and backend timing are independently
resolved. Do not register production imports on this static evidence alone.

### TO root / w21-aggregate — no shared build activity (2026-10-07)
What: This package changes only owned documentation/metadata/status/outbox;
private evidence and replay are under ignored `build/w24-bink-frames/`.
Why: No authored C or runtime change; no compiler/aggregate/canonical build
was run. Inherited dirt was preserved. Aggregate green status is not claimed.
Blocking: no. Current menu/hero/save evidence and the last reported 15/46 review
count are not extended; unit creation recovery remains with its active owner.
