# Exact 1.14b Bink frame ABI: bounded Glide path

The four frame imports have a verified static machine contract for frame helper
`0x0050de50` and enclosing loop `0x0050df40`. This is an evidence handoff for
render integration, **not a ready renderer or playback implementation**. Packed
32-bit output and byte pitch are established; channel order, alpha semantics,
scaling parity and sound remain open gates.

Facts: [cine_frames_verified.json](../../metadata/abi/cine_frames_verified.json).
Source ownership and object prefix remain governed by [CINE_ABI.md](CINE_ABI.md).
The active wave-23 lifecycle outbox was read and described implementation in
progress, not a published ready package. No lifecycle/runtime/catalogue edits
are part of this work.

## Identity and independent method

The frozen inputs are the exact local `priv/game/1.14b/PC/` pair:

- `Game.exe`: 3,590,120 bytes, file version `1.14.1.68`, SHA256
  `0680e266b1fbbc8e7815b0a7c4f67267de38fd9063fceeae2da0306389a52178`.
- `binkw32.dll`: 200,704 bytes, file version `3.0.0.0`, SHA256
  `3cd2c70b7245d5d358a5d7d36c8ec68195818a3197cf02d72debeb6f7cd4f273`.

The game and DLL preferred bases are `0x00400000` and `0x10000000`. Fresh LLVM
x86 disassembly of private frozen copies, stdlib PE import/export parsing,
raw-operand checks and bounded manual dataflow review establish the facts below.
The prior wave-22 document and metadata supplied leads, not an assumed SDK ABI.
No new Ghidra session, outside header, web source, binary execution or C code was
used. Private binaries/disassembly live in
`build/w24-bink-frames/audit-sd82sl83/`; only addresses, hashes and authored facts
are in this package. Fourteen exact binary intervals are recorded with exclusive
end addresses. The enclosing game function ends at `0x0050e16f`, including its
three-byte return instruction.

## Calls and observable results

All arguments are 32-bit x86 stack slots, beginning at entry ESP+4; cleanup is
callee-side stdcall. Original source typedefs and declaration spelling are not
claimed.

- `_BinkDoFrame@4`: ordinal 20, DLL VA `0x10009240`, game IAT `0x006cd524`,
  call `0x0050de66`. One object-address argument. All three inspected exits
  return EAX=0: null, current frame already decoded, and normal completion.
  The game ignores EAX. Zero is therefore **not a decode-failure indication**.
  Normal processing records the current frame as decoded before returning;
  it does not advance the public current-frame field at +0x0c.
- `_BinkNextFrame@4`: ordinal 33, DLL VA `0x10009720`, IAT `0x006cd51c`,
  call `0x0050df27`. One object-address argument. The selector updates +0x0c
  before return: current+1 while current<total, otherwise 1. The reviewed game
  caller does not invoke it when current==total. EAX is ignored; no success-code
  contract is established. The null path preserves incoming EAX.
- `_BinkWait@4`: ordinal 51, DLL VA `0x10009a10`, IAT `0x006cd528`,
  call `0x0050e109`. One object-address argument. Zero permits a frame-helper
  call; nonzero takes the game's `Sleep(1)` branch before another message-loop
  iteration. Vendor return branches produce 0 or 1, not milliseconds to sleep.
- `_BinkCopyToBuffer@28`: ordinal 18, DLL VA `0x10008b80`, IAT `0x006cd520`,
  call `0x0050deef`. Seven arguments detailed below. Null object or destination
  returns zero; common nonnull completion returns one. Even an unhandled format
  dispatch reaches that completion, so one is not proof of a valid copy or
  presentation. The game ignores EAX.

## Destination, pitch and format

Copy argument order is object, destination address, signed byte pitch,
destination-height parameter, destination x, destination y, flags. The height
parameter participates in negative-pitch rebasing; this caller passes the movie's
effective object height (+4), **not a separately queried framebuffer height**.
Do not infer destination capacity from that argument.

The helper creates a 20-byte lock record: +0 is initialized to 20, and +4, +8,
+12, +16 to zero. Dynamic name bindings independently identify global
`0x00876b94` as `grLfbLock` and `0x00876b90` as `grLfbUnlock`. Lock arguments
are `(1, 0, 5, 0, 0, record_address)`; on nonzero lock return, the copy receives
record +4 as destination and record +8 as pitch. Unlock receives `(1, 0)`.
The returned meanings of record +12/+16 and formal Glide enum names were not
established. No SDK structure was substituted for the observed record.

Copy flags come from `0x00878d54`, initialized to 2 in the enclosing open path.
The vendor merges these with object flags masked by `0x70030000`, then selects
format from the low nibble. Format 2 dispatches through table entry
`0x100091c4` to `0x10008e61`, which calls exported `_YUV_blit_32bpp@48` at
`0x1000bea0`. Its descriptor at `0x1002da88` specifies four bytes per pixel.
For the reviewed positive-pitch addressing, the first destination address is
`destination + y*pitch + x*4`. **Do not treat this as verified RGBA/BGRA or an
alpha contract**: CPU-specific conversion paths and their complete component
packing were not independently established here.

For negative pitch, the copy wrapper first rebases destination by subtracting
`(height-y-1)*pitch`, then clears y before dispatch. This describes the observed
arithmetic, not approval to support every negative-pitch or scaling mode.
The adapter needs checked extent arithmetic, permissions, destination lifetime
and an independently confirmed pixel format before writing guest storage.

The game calculates horizontal centering from display width minus effective
movie width, logically shifts right by one, then rounds upward to a multiple
of four pixels. Vertical centering uses display height minus effective movie
height and a logical right shift by one. There is no verified oversized-movie
clamp; these subtractions can underflow. The output dimensions may already
reflect open/header scaling flags, as described in CINE_ABI.

## Sequencing, timing and failure behavior

Wait occurs outside the helper and its critical section. An active helper
calls DoFrame first, then enters the critical section, locks, copies and
unlocks, leaves the critical section, and compares current (+0x0c) with total
(+8). Equal sets completion global `0x00878d58` to 1; otherwise it calls
NextFrame. A failed lock skips copy and unlock but still reaches the completion
check/advance. DoFrame therefore cannot be replaced by an operation that
advances current immediately: the caller must still copy and test that frame.
The caller may revisit the final frame until its enclosing exit condition fires;
DoFrame's already-decoded guard matters.

Wait uses imported `timeGetTime`, rate numerator/divisor fields at +0x14/+0x18,
and private processed-count/time-origin state. Null or no processed frame
returns zero. On the ordinary timing branch, the elapsed unsigned tick count
is compared with the integer deadline derived from processed frames, origin
count, 1000, rate divisor and rate numerator. It returns one before the deadline
and zero at/after it; rate numerator zero also yields zero on this branch.
Private pause/service conditions can return one earlier, and the function can
service internal activity and invoke `Sleep(0)`. It is neither a pure query nor
a guaranteed blocking delay until the next frame. Full wraparound, lateness
rebasing, audio synchronization and service parity are not specified here.

## Remaining integration gates

The enclosing path references BinkSetSoundSystem and BinkOpenDirectSound.
**Sound callback ABI, sound flags, track selection and synchronization remain
unknown** in this package. Neither silence nor successful sound is implied.
Other render callers, other copy formats, masked copies, complete scaling
behavior, decoder failure policy, guest framebuffer allocation/capacity and
presentation remain to be validated. The four-field guest prefix from wave 22
is a minimum caller requirement, not the full vendor object layout.

This evidence can guide separate frame operations, truthful current-frame
updates, copy argument extraction and wait polarity. It does not authorize
production import registration or support guessed formats. No fake adapter,
placeholder renderer or runtime changes were added. The known menu/hero/save
state and prior 15/46 reviewed-target count are background only; active unit
creation recovery belongs to its owner. No world frame, Apple launch,
multiplayer or guest-resume proof is added.

## Verification

From the shared repository root:

```
nice -n 10 python3 build/w24-bink-frames/verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

The private replay checks exact input identities and resource versions,
14 range hashes, four import/export bindings and call operands, 40 instruction
anchors, eight cleanup exits, three DoFrame zero-return exits, the format-2
jump-table entry, four-byte descriptor, lock/timer names and four private
artifact hashes. First successful output:
`build/w24-bink-frames/verify-y4laqik4/result.txt`.
These checks pin the reviewed evidence; they do not mechanically prove every
semantic interpretation or execute vendor code. The ignored replay script is
available locally, not part of the tracked deliverable. No compiler or aggregate
build was run: there is no new C, and shared build outputs remain untouched.
