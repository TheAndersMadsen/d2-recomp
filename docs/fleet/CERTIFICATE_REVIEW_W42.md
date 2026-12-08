# Independent certificate assembly review, wave 42

Review complete for the authored cases below. No production defect reproduced;
no production edit proposed. This reviews the opt-in assembly documented in
[COOPERATIVE_CERTIFICATES.md](COOPERATIVE_CERTIFICATES.md), not gameplay,
startup authorization, or macOS/iOS release readiness. The accepted early Linux
gameplay closure remains separate and unchanged.

## Evidence and tested boundaries

`tests/astra_wave42/test_certificate_review.py` independently constructs two
small P-code functions, one alternate entry and an authored direct tail thunk.
It calls the actual `pcodelift.emit_tu`, `build_game.synthesize_thunks`,
`lift_all`, `compile_all` and `archive` APIs. It links generated objects to the
frozen real CPU/address-space implementations and runs the exported catalogue
validator and session constructor. It does not mock issuance, compilation,
archive creation or session admission. No private game input is read.

- Collector: nine rejection cases cover missing alternate-entry certificate,
  duplicate, old/future ABI, malformed initializer, mismatched function, extra
  certificate, empty target set and duplicate target input.
- Native audits: eighteen rejection cases cover incorrect entry type/address,
  symbol/hash, blank/non-string audit, schema/ABI types and versions, malformed
  collection, extra top-level key, missing/duplicate declarations, non-object
  document, duplicate JSON key, omitted audit for a real synthesized thunk,
  exact-body drift after signing and declaration for an absent thunk. Empty
  native input with no audit file is explicitly accepted.
- Override gates: both lifted function and alternate-entry collisions reject
  even with matching audit declarations; CRT overrides, CALLOTHER and an unknown
  diagnostic opcode reject despite a valid audit for the separate native thunk.
- Linked positive control: all four generated entries are present in JSON and
  linked catalogue; all admit into the constructed session; the audited thunk
  calls the generated callee and the callee suppresses effects after stop.
  This tests this direct forwarder only, not arbitrary native thunk safety.
- Linked negative controls: changed target count, address or function and changed
  native certificate ABI or function make validation false and constructor NULL.
  Removing an alternate certificate causes an undefined-symbol link failure.
  Defining an unreviewed replacement function before the unmodified archive
  causes a duplicate-function link failure: the strong certificate reference
  forces inclusion of the original function's object as well.

A matching source hash and nonempty audit string remain an external reviewer
assertion, not automated proof of native behavior. Arbitrary replacement of
both function and certificate objects, linker options that discard duplicate
symbol checks, runtime dispatch overlays, import adapters, unresolved resolvers,
worker admission and cleanup are outside this tested contract. No blanket
claim is made that any possible native override or link customization is safe.

## Reproduction

Run these sequentially (one compiler at a time, no aggregate build):

```sh
CC=gcc nice -n 10 python3 tests/astra_wave42/test_certificate_review.py
CC=clang nice -n 10 python3 tests/astra_wave42/test_certificate_review.py
python3 tools/repo_guard.py tree
```

Actual results on 2026-10-07:

```text
GCC 16.1.1: build/w42-certificate-review/run-42tyh6lt
Ran 4 tests in 2.866s
OK
LIVE_DRIFT []

Clang 22.1.8: build/w42-certificate-review/run-kguise7z
Ran 4 tests in 2.847s
OK
LIVE_DRIFT []

Both runs:
COLLECTOR_REJECTIONS 9
LINKED_NATIVE_ALT_CATALOGUE_PASS entries=4 stop_guard=1
UNREVIEWED_FUNCTION_ONLY_OVERRIDE_LINK_REJECTED
LINKED_MISMATCH_REJECTIONS 5
MISSING_LINKED_CERTIFICATE_REJECTED
NATIVE_REJECTIONS 18
OVERRIDE_GATES_REJECTED 5

repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

Complete logs: `build/w42-certificate-review/verify-gcc.log` and
`build/w42-certificate-review/verify-clang.log`. Each unique run freezes Python
imports, runtime headers, CPU/address-space sources, import metadata and test
source, with `manifest.json` hashes and `drift.json`. Compiler dependency/object
manifests, generated sources, archives and per-link diagnostics remain inside
that ignored run. Compiler flags include C11, `-Wall -Wextra -Werror` and the
existing generated-code unused-parameter exemption. Compiler children inherit
nice 10; `compile_all` and lifting use jobs=1. Compiler temporaries use the
run's own `tmp/` directory.

Reviewed input SHA-256:

```text
2fc4c4934c94c9464d2f74ea6fb30b22ee5fbec19e6603715b0604cfa4492b72  tools/recomp/build_game.py
ecd7475046c3c90f034cf85a150d4154f98de96b9fa31cc25c6924c3edbabc09  tools/recomp/pcodelift.py
d723e2708f0928ea7c8ed3b1e2f23883b0aa9924d4f8b0ed04298afd84bb0263  tests/astra_wave42/test_certificate_review.py
```

An initial test-authoring failure in `run-s3h_sa4r` incorrectly zipped source
order to the builder's sorted object order for the missing-certificate case.
The test now selects objects by the compiler result's explicit `src` field;
both final runs above verify the intended undefined certificate diagnostic.
This was a review-harness defect, not a production finding.

No real translation/boot, broad regression rerun, shared aggregate build, git
write or production mutation was performed. Root owns integration. Optional
focused test registration belongs to w40-focused-registration; no Makefile/CI
change is included here. The next useful action is root's review of this evidence
and any separately authorized launch owner's source/object-bound native audits.
