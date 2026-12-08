# Bink lifecycle binding (wave 23)

The optional isolated lifecycle is implemented against the bounded exact-1.14b
facts in [CINE_ABI.md](CINE_ABI.md) and `metadata/abi/cine_verified.json`.
Default stubs and production registration remain unchanged. This package
must not be enabled for actual gameplay: frame, copy, wait, surface and sound
imports remain unsupported. Smacker is unchanged. No catalogue promotion,
boot, host.mk or CMake change is included.

## Supported contract

`d2r_audio_set_bink_lifecycle` installs host callbacks during quiescent setup.
The adapter consumes the existing two/one stdcall arguments. In optional mode,
BinkOpen returns a guest address or zero; BinkClose accepts NULL and preserves
incoming EAX as a deterministic no-result policy, not a success code. Default
unbound imports retain their historical diagnostic zero returns. Call counts
count invocations, including optional successful lifecycle calls.

`d2r_cine_binding_create` binds one arena and an explicit decoder backend.
Only flags **0x00800000** are accepted. Filename mode, memory mode, extra bits
and all dimension overrides (including the three observed game override
modes) fail before source I/O. Zero override can inherit header flags, so the
backend must positively establish a zero header dimension mode; unknown or
nonzero modes fail. The binding never assumes encoded dimensions always equal
effective dimensions. It does not guess a Bink header byte offset.

The backend must validate Bink format and provide truthful width, height and
exact total frames. The adapter publishes exactly the verified little-endian
32-bit fields: width +0, height +4, total frames +8, current frame +12 = 1.
No additional vendor structure fields or native pointers are exported. The
page allocation is an implementation detail, not a recovered object size.

## Borrowed source and ownership

`d2r_file_copy_borrowed_tail` resolves the existing Winshim file handle while
holding its recursive file-table lock. It requires read access, captures the
current cursor, measures the remaining tail, restores the origin after size
measurement and copies through that same stream. It never reopens a pathname,
interprets the integer handle as a guest pointer, or calls CloseHandle. Source
writes are not performed. The guest remains responsible for CloseHandle.

Successful copying advances the cursor to EOF; no vendor-compatible exact
final cursor is promised. ABI evidence permits advancement and establishes no
restoration promise. A failed/short read can also advance it. Unsupported flags
are rejected before reads. A tail larger than the configured bound is rejected;
the binding permits at most 64 MiB. Copying an entire archive suffix can reject
otherwise valid movies in large archives. This limitation is deliberate until
an independently validated movie extent is available. External host processes
mutating a file during its copy are outside the snapshot guarantee.

Copied bytes remain immutable until backend close completes. Even a backend
failure with a partially created session invokes close once, then frees bytes.
Invalid or unknown metadata follows the same rollback. A successful open with
NULL session is rejected. Early caller close or registry reset cannot redirect
an existing movie to a newly reused file slot: no source handle is retained.
Existing Winshim integer handles lack generations; a raw stale file value
reused by a later CreateFile cannot be distinguished from that new handle.
This package does not change that general handle ABI.

## Guest storage and shutdown

The host dedicates an initially unmapped page-aligned range, 1–4096 pages,
which no other host or guest mapping owner may change. Each successful open
consumes a fresh page, even after close/reset. Addresses are never recycled
within this binding. Exhaustion fails closed before decoder/source access.
Do not replace a binding at the same range during the same guest session.
Unknown, interior, wrong-arena and already-closed object values are ignored;
they never cause guest dereferences or close another decoder. This is a defensive
host policy; the vendor ABI does not promise duplicate-close support.

Close clears the verified prefix, closes the decoder, releases its bytes, and
unmaps the page. Unmap failures retain mapping ownership for a later explicit
reset/destroy retry, without repeating decoder cleanup. The normal owned RW
prefix is cleared even on that failure path. Host/guest mapping changes to the
dedicated range violate the contract. There is no invented close EAX error code.

All installation, calls, reset and teardown require external serialization;
callbacks must return normally and cannot reenter the binding. Stop guest work,
uninstall callbacks, reset/destroy the binding, then tear down the arena.
Registry/dispatch reset alone is not the binding's reset. An arena owner callback
provides fallback decoder/byte cleanup on successful arena destruction; the
host still destroys the binding object afterwards. Backend context must survive
until that point. Callback replacement does not implicitly destroy its prior
host context: the embedder must reset/destroy that owner explicitly.

## Verification and limits

From the repository root:

```sh
nice -n 10 python3 build/w23-bink-lifecycle/verify.py
nice -n 10 python3 build/w23-bink-lifecycle/real_verify.py
nice -n 10 python3 tools/repo_guard.py tree
```

The ignored runners freeze/hash inputs in unique private directories, run one
nice-10 compiler at a time, use C11/Wall/Wextra/Werror, then GCC, Clang and Clang
ASan+UBSan with leak detection. Exact commands/logs live beside each binary.
The committed standalone fixture is `tests/astra_wave23/bink_lifecycle_test.c`.
It links cine_binding.c, audio_stub_adapters.c, winshim.c, address_space.c,
with `-Iruntime/include -Iplatform/host -pthread -lm`. It captures real adapter
registration callbacks; it does not pretend to be a full IAT integration test.
The existing audio fixture separately checks IAT routing and stdcall cleanup.

Authored synthetic cases cover nonzero archive origin, four guest fields,
unbound defaults, NULL/invalid close, preserved EAX, forbidden flags, unknown
and nonzero header modes, zero metadata, failed/partial decoder opens,
success-without-session rejection, wrong arena, guest-pointer-looking source,
copy size limit, read-access denial, retained bytes after early caller close,
registry reset, explicit reset twice, stale object close after later opens,
slot exhaustion, and arena-owner cleanup. Existing audio stub, Winshim and
w22 async-source regressions are also rerun. No fault-injected malloc/unmap
failure coverage is claimed by this package.

The private real probe copies the existing ignored `build/dbg_bliz.bik` behind
an authored seven-byte prefix. The binding's source capability feeds the real
`d2r_cine_open_memory` decoder; one Bink video frame is decoded. Guest open is
then **correctly rejected**, because `d2r_cine_info` exposes neither an exact
total-frame count nor verified header dimension mode. Partial session and input
memory are released once; the caller handle remains open. GCC/Clang/sanitizers
pass this bounded integration. This is real decode/rollback evidence, not a
successful real-media guest lifecycle or playback demonstration. No private
movie bytes or decoded output are tracked.

A production backend needs validated metadata support before it can implement
this contract. Do not estimate total frames using fps times duration. Build and
isolated-harness registration are proposed to their owner in the wave-23 outbox;
actual game activation remains gated on all remaining imports and their tests.
Full aggregate `make poc test runtime` and canonical/boot work remain with the
aggregate/world owner; this package performs focused frozen verification only.
