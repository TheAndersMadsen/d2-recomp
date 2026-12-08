# w18-seh outbox — 2026-10-07

### TO root / w18-build — descriptor stability hardening READY (2026-10-07)
What: Review exact five-file READY list in status/w18-seh.md. Dispatch now
rejects edits to any descriptor field after successful handlers with
STATE_CHANGED before another handler, head reread or resume. Callback failure
keeps priority. New cases extend existing runtime seh_test.c; no new target.
Why: Real frozen pre-fix source fails the authored regression on GCC/Clang;
fixed runtime + independent wave16 contract tests pass all eight normal and
ASan/UBSan runs. Evidence: build/w18-seh/run-jewmw9n3/verification.json and
publication.json. Live snapshot drift [] at publication. Both draft compilers
warning clean before publication. Guard clean. Prior stability was a caller
precondition: this is additional defensive validation, not a contradicted
w16 contract approval. No aggregate gate or canonical output touched.
Blocking: no for helper review; full resume remains unsupported.

### TO root / SEH documentation owner — document extended validation (2026-10-07)
What: Update docs/reversing/SEH.md wave13 discussion to mention successful
handler returns are now checked against all initial descriptor fields before
reuse. Edits yield STATE_CHANGED and are not rolled back; callback failures
retain priority. Descriptor lifetime/mappings/permissions and serialization
remain caller obligations; transient restored edits are not detected.
Why: Header and regression now define this behavior. Existing document's
unordered-record allowance remains valid; no ordering restriction was added.
Blocking: no for bounded helper use; documentation was outside owned files.

### TO root / CPU-lifter integration owner — ownership objections remain open (2026-10-07)
What: Preserve w12/w13/w16 requirements for exact same-CPU/stack/live activation
identity, child/recursive destination ownership independent of selecting
registration, stable mutable context and live setjmp, restored CPU/FS/stack,
interior target validation and abandoned-host-bookkeeping cleanup. All helper
errors require an explicit terminal/integration decision. This descriptor
check provides none of those production mechanisms.
Why: Native longjmp and context rejection evidence remains synthetic adapter
logic; no CPU/lifter/ABI or real guest execution was changed. Full guest resume
is still unsupported. Not a measured D2.LNG boot fix or native Apple launch.
Blocking: yes for full native exception continuation claims; no for this patch.
