# w22-cine-abi outbox

### TO root / w21-cine-adapter — bounded Bink ABI gate resolved (2026-10-07)

What: review `docs/reversing/CINE_ABI.md` and `metadata/abi/cine_verified.json`
before assigning the lifecycle implementation. Exact 1.14b game/vendor hashes
are recorded. Three recovered game callers pass a borrowed Win32 file handle
with `0x00800000`, not a filename or memory pointer. The current file position
is the movie origin. Game source helper `0x00414aa0` opens the raw file/archive
handle and positions it for the movie member. The vendor leaves this borrowed
handle open; the game closes it after BinkClose or failed BinkOpen.

The returned object is not opaque. Verified 32-bit guest reads are width +0,
height +4, total frames +8, current frame +12. Current frame starts at 1.
Dimension overrides affect width/height; zero override can inherit header
flags. Close consumes one pointer, permits zero, invalidates the live object,
and has no result consumed by these callers. Do not invent a close success
value or treat recovered machine arguments as a complete SDK declaration.

Why: `nice -n 10 python3 build/w22-cine-abi/verify.py` produced
`ABI evidence: VERIFIED BOUNDED; runtime/playback: NOT IMPLEMENTED/NOT RUN`.
Actual evidence: `build/w22-cine-abi/verify-21l_bxb9/result.txt`; private source
audit `build/w22-cine-abi/audit-3vqlwhmd/`. Both exact binary hashes, 15 hashed
VA intervals, 3 open/6 close sites and 15 field reads passed; original catalogue
and audio-stub source drift was none. Ghidra and independent raw LLVM evidence
are local only. No vendor-version acquisition blocker remains for this pair.

Blocking: no for the bounded static ABI evidence; yes for real playback until
the remaining frame/copy/wait/sound interfaces and integration are implemented
and verified. No runtime or catalogue change is included.

### TO root / file-owner / host-owner — correct source bridge proposal (2026-10-07)

What: provide an explicit host-side route from the existing guest Win32 handle
plus captured movie origin to bounded decoder source bytes. Preserve caller
ownership and permit its subsequent CloseHandle. Avoid a fresh pathname open
that loses the archive member origin. Retain host memory for the entire
`d2r_cine_open_memory` to `d2r_cine_close` lifetime. Add rollback/reset tests,
including nonzero origin and failed open, before optional binding activation.

Why: the prior memory/path ambiguity is now resolved by vendor helper
`0x10001150`, reader `0x10001210`, close helper `0x10001660`, and the game
source/cleanup paths. This requires a file-owner capability, not interpreting
the numerical source handle as a guest pointer. The current ABI catalogue
remains partial; any bounded promotion belongs to its owner after review.

Blocking: yes for a truthful host bridge. No cross-owner edits were made.
