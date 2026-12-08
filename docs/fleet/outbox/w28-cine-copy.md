# w28-cine-copy handoff

Bounded helper ready for review. See [contract and verification](../CINE_FRAME_COPY.md)
and [status](../status/w28-cine-copy.md). Only assigned source/header, fixture,
documentation and private build files changed.

The source contract is explicit RGBA8 bytes, positive pitch, truthful capacity
and established zero dimension mode; cine.h and cine_ffmpeg.c supply layout
provenance. Copying known pixels establishes BGR0/RGB0 packing only, never Bink
YUV numerical parity. Effective flags merge inherited 0x70030000; only 2/0x10002
are supported. Unsupported flags, gray and scaling fail unchanged.

Destination facts must come from the host lock/allocation owner, independently
of movie height. Entire declared allocation must be arena RW (host_ptr requires
READ); no writes occur before permissions/extent/overlap preflight completes.
Source and mappings require external serialization. 64 MiB capacities bound
work; no callback installation or default capability promotion occurs.

Verification: GCC, Clang, Clang ASan+UBSan each pass 208 checks with source and
guest guard pages, exact pixels and rejected-write preservation. Source drift
none; repo_guard clean. Frozen run build/w28-cine-copy/verify-qywsj43k.
Commands and portable recipe are in the document. Full aggregate not run.

PROPOSALS (not applied): build owner may register this isolated synthetic test,
linking only cine_frame_copy.c and runtime/src/address_space.c with the two
include paths. Do not add production imports as a consequence. Metadata w27
retains exact total-count/mode ownership. Future frame owner must separately
implement DoFrame/NextFrame/current publication/Wait and obtain real surface
capacity/lifetime before calling the helper. Alpha presentation, sound and
colorimetry remain separate gates. No changes requested to current lifecycle
fail-closed metadata checks.
