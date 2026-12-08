# Opt-in generated cooperative certificate assembly

Wave 41 adds `--cooperative-certificates` to `tools/recomp/build_game.py`.
Default generation remains legacy. The option routes each shard through the
completed `pcodelift.emit_tu()` issuer and collects its ABI-1 certificate objects.
It does not certify the accepted canonical archive, enable startup, or prove
real-game shutdown. No private export, retranslation, or boot was performed.

The build requires one correctly named, function-matched ABI-1 certificate per
sorted generated dispatch target: function, alternate entry, and synthesized
thunk. Missing, duplicate, malformed, extra, old-ABI, or mismatched certificates
fail generation. Certificate syntax/version changes require an explicit build
collector update; the collector never upgrades old certificates by address.
The lifter still rejects CRT replacements, every CALLOTHER (including LOCK),
and diagnostic-hook/trap paths. This task does not alter those gates.

Cooperative generation requires a fresh `out/src` and no existing archive in
that output directory. Use a unique output path for every attempt, including
retry after failure. The option cannot be combined with the legacy proof,
proof-only, or internal oracle routes. `--lift-only` collects sources but does
not establish a compiled archive. Check `build_report.json` status and library
provenance before consuming an archive; the certificate JSON alone is not a
successful compile claim.

## Explicit native declarations

Synthesized thunks bypass the lifter and therefore receive **no implicit audit**.
If any are present, `--cooperative-native-audits PATH` must supply exactly one
source-pinned declaration for each. There are no wildcard declarations. The
strict JSON structure is:

```json
{
  "schema_version": 1,
  "abi": 1,
  "overrides": [
    {
      "entry": 12288,
      "symbol": "f_00003000",
      "source_sha256": "SHA256_OF_EXACT_SYNTHESIZE_THUNKS_BODY_UTF8",
      "audit": "Reviewer/evidence and callback, stop-propagation, lock and cleanup scope"
    }
  ]
}
```

The shown digest is a placeholder, not an accepted declaration. Compute the
actual digest with `hashlib.sha256(thunks[entry].encode()).hexdigest()` over the
exact string returned by `build_game.synthesize_thunks(module, reader, meta_doc)`.
The declaration is an externally performed audit assertion, not an automated
proof. Audit the resulting call/dispatch behavior and all native boundaries it
can reach before signing that assertion. Empty audit text, duplicate JSON keys,
duplicate entries, wrong symbols/hashes/schema/ABI, missing or extra targets
are rejected. Omitting the file means an explicitly empty native set; it only
works when there are no thunks.

This mechanism supports build-owned synthesized thunk bodies. It does not
support CRT predicates or authorize arbitrary link-time replacements of lifted
functions. Such replacements need their own source/object-bound audit and
certificate issuance mechanism before inclusion. In particular, USER32 and CRT
subset tests are not declarations of globally safe adapter registries.

## Exact launch-owner inputs

For an independently authorized fresh build, supply explicit `--pcode`, `--meta`,
`--image`, `--out` (unique ignored path), `--cooperative-certificates`, `-j 1`,
and either `--no-supplement` or the existing hash-pinned `--supplement-manifest`.
Add `--cooperative-native-audits` when thunks exist. Run under `nice -n 10`.
These are integration inputs, not instructions to retranslate the accepted game
as part of this wave. Real-game work remains with its assigned owner.

The generated archive and `src/game_protos.h` expose:

```c
extern const d2r_guest_certificate *const g_d2r_game_certificates[];
extern const uint32_t g_d2r_game_certificate_count;
int d2r_game_validate_certificates(void);
d2r_guest_session *d2r_game_create_guest_session(void);
```

The validation function checks linked target count, every target address and
function, and every linked certificate's function and ABI. The constructor
returns NULL on mismatch; otherwise it calls the real
`d2r_guest_session_create()` with the generated immutable array. Strong symbol
references require the actual certificate objects at link time. No startup or
CPU binding happens automatically.

A launch owner needs the newly compiled archive, its generated header,
`cooperative_certificates.json`, and successful build report/library provenance,
all from the same frozen build. Link matching core ABI sources. Validate before
creating/binding the session, and keep the installed dispatch table consistent
with this catalogue: replacing it with runtime overlays is outside this proof.
If additional native guest-function certificates are needed, validate generated
coverage first, independently audit and validate those additional certificates,
then pass the explicit complete union to `d2r_guest_session_create()`.
The generated constructor itself covers only the generated targets.

Outstanding launch obligations include audited shim and unresolved-resolver
registrations, all native callback paths, worker admission/session binding,
explicit STOPPED outcome consumption, lock-safe unwinding, and all producer
fences/joins before destroying the session, CPU/TEB, tables, image or arena.
The catalogue neither joins workers nor certifies these external paths. No
accepted legacy canonical certificate, global USER32/CRT safety, or real-game
activation is claimed.

## Verification

Run sequentially, one compiler at a time:

```sh
CC=gcc nice -n 10 python3 tests/astra_wave41/test_cooperative_certificates.py
CC=clang nice -n 10 python3 tests/astra_wave41/test_cooperative_certificates.py
```

Each run freezes Python tools, runtime headers, CPU/address-space implementation,
import metadata and the test under a unique ignored
`build/w41-certificate-assembly/run-*` tree. It records hashes and reports live
source drift. Outputs stay within that tree. Tests exercise actual emitter,
thunk synthesis, build CLI on an authored small PE/P-code input, compiler,
archiver, session admission, alternate-entry coverage, and stop guards; a
separately linked old-ABI or wrong-function certificate must be refused at
runtime. Audit rejection cases and unchanged legacy mode are also checked.
This is authored infrastructure evidence, not gameplay or launch acceptance.
