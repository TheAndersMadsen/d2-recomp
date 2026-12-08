# w24-bink-frames status

Task: Independent exact 1.14b frame ABI evidence for one bounded Glide path.

STATUS: done for bounded static evidence; partial for the complete render
integration contract because pixel component order/alpha, scaling parity and
sound ABI/flags remain unverified. No implementation or playback claim.

READY TO COMMIT — evidence only, exact files:

- `docs/reversing/CINE_FRAME_ABI.md`
- `metadata/abi/cine_frames_verified.json`
- `docs/fleet/status/w24-bink-frames.md`
- `docs/fleet/outbox/w24-bink-frames.md`

VERIFY (repository root; private replay is available in this shared workspace):

```
nice -n 10 python3 build/w24-bink-frames/verify.py
```

Actual output:

```
PASS 2 exact binary identities, sizes, PE versions and image bases; fresh LLVM disassembly
PASS 14 raw-binary VA interval hashes
PASS 4 export ordinals/RVAs, game IAT bindings and actual indirect call operands
PASS 40 operand/control-flow anchors, 8 callee-cleanup exits, 3 DoFrame zero-return exits
PASS format-2 dispatch to exported 32bpp blitter, 4-byte descriptor, Glide names and timing/lock imports
PASS 4 private-artifact hashes; runtime/format limitations retained
STATIC ONLY: no vendor execution, compiler, aggregate, runtime integration or playback test
OUTPUT build/w24-bink-frames/verify-y4laqik4/result.txt
```

```
nice -n 10 python3 tools/repo_guard.py tree
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Private frozen input and disassembly:
`build/w24-bink-frames/audit-sd82sl83/`. No shared output or git writes, installs,
schedules, delegation, C drafts, compilers or runtime/aggregate runs. The
no-shared-output constraint takes precedence over a shared aggregate rerun;
this package does not assert aggregate green. No existing owner files changed.

PROPOSALS: Lifecycle/render owner should preserve separate DoFrame/NextFrame
operations, implement zero-ready Wait polarity, and validate mapped guest
storage against returned byte pitch and placement. Copy's height argument here
is movie height, not a verified framebuffer capacity. Resolve pixel packing,
scaling and sound before activating frame imports. Proposals only.

NEXT: Trace the selected 32bpp converter's channel packing and CPU dispatch with
independent exact-pair evidence; then validate a private authored destination
fixture and a backend timing contract. Runtime integration remains separate.

Limits: No vendor execution or complete SDK ABI; no new boot, menu, hero/save,
world-frame, Apple-launch, multiplayer or guest-resume proof. Prior reported
15/46 reviewed targets remain background. Unit creation recovery is active
under its existing owner.
