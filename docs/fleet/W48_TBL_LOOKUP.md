# W48 TBL lookup production repair

Owner: `w48-tbl-lookup`, 2026-10-08. Status: complete within assigned scope.

Production C now resolves all **24,238 / 24,238 named-record queries** in
the six frozen W45 tables, with exact expected first-match node Index,
value length and value bytes. This ran independently under GCC and Clang,
both normally and with ASan+UBSan. This is table-reader progress, not a
claim about game boot, rendering, language conversion or gameplay.

## Implementation

`d2r_tbl_hash_name` now returns the raw signed-byte ELF-style accumulator
specified in W47, stopping at NUL and preserving case. Unsigned arithmetic
implements explicit sign extension, so host `char` signedness is irrelevant.
Lookup reduces the hash by the table size, skips every active byte other
than 1, ignores stored node hashes, and returns the first exact key match's
node Index. Slot advancement wraps without computing `home + tries`.

Probe work is bounded by `min(HashMaxTries, HashTableSize)`: with an
immutable borrowed buffer a second lap cannot discover a new first match.
Zero budget misses. The original helper may revisit slots with oversized
budgets; this reader's cap is an equivalent result with bounded work.
Open/count/record access use the same active==1 eligibility. Invalid payloads
in eligible nodes reject open and now leave the handle entirely zeroed,
matching the existing documented failure contract.

The existing `#N` API is deliberately preserved: any initial `#` selects
strict decimal record addressing, including leading zeroes; malformed,
overflowing and out-of-range tails miss. Record addressing reports N and
bypasses named-probe budgets. Named lookup reports node.Index even when
that differs from record position. Literal `#` names remain inaccessible
by name; record access still reaches them. No named-only API was added
because no caller need was established. This policy and empty-key lookup
are explicitly distinguished from the original public engine wrapper.

## Tests and historical evidence

W45's reusable builder/reference/harness interfaces remain. New `tbl_hash`
is used for fixture placement and reference probes; old `sdbm` and
`find_true_sdbm_collision` helpers remain callable for historical consumers.
The authored collision is now `aq` / `ba`, raw accumulator 1665. Bucket
key generation includes the low nibbles required by ELF hashing.

The real suite reuses files only from
`build/w45-tbl_verify/run-20261008-090916-337425/real/`, checking the six
previously frozen SHA-256 identities before use and after the run. No
extraction occurs. Named counts remain W45's record-based counts excluding
empty, `x`, and `X`; duplicate names are checked against the first probed
match, not incorrectly against each duplicate's own Index. The five patch
stored-hash exceptions (indices 382, 660, 661, 959, 1005) are pinned and
covered by the actual C calls.

W45's zero-hit regression is replaced by this C coverage. W44/W47 historical
evidence documents are unchanged. The wave2 suite retains the immutable
run-001 zero-hit evidence under an explicitly historical test name, updates
its synthetic reference to ELF/active==1/stored-hash ignored, and corrects
its old MaxTries header read from offset 8 to offset 13. Synthetic miss
coverage now uses a zero budget; an unrelated stored hash cannot cause a
miss when the entire table is searched.

Coverage includes independent original-engine hash vectors, signed bytes,
NUL termination, empty keys/values, case mismatch, true hash collisions,
wraparound and exact budget boundaries 0–4, inactive gaps, active=2 with
an invalid payload, arbitrary/oversized stored hashes, duplicate first
match and non-positional node Index, legacy # policy, UINT32_MAX budgets,
invalid indices, hostile geometry/offsets/lengths, unterminated keys, every
fixture prefix and per-byte garbling. Values remain bounded byte views;
this change does not add text decoding or a new trailing-NUL policy.

## Verification

Exact comprehensive command (private reproducible driver; serial nice 10,
unique output directory per run):

```sh
nice -n 10 python3 build/w48-tbl-lookup/verify.py
```

Final output:

```text
gcc-plain-compile PASS
gcc-plain-test PASS
gcc-sanitized-compile PASS
gcc-sanitized-test PASS
gcc-unsigned-char-compile PASS
gcc-unsigned-char-test PASS
clang-plain-compile PASS
clang-plain-test PASS
clang-sanitized-compile PASS
clang-sanitized-test PASS
clang-unsigned-char-compile PASS
clang-unsigned-char-test PASS
real-plain PASS
real-sanitized PASS
wave2 PASS
repo-guard PASS
FROZEN: five source/test hashes unchanged; drift none
ARTIFACTS: /srv/dev/.t3/worktrees/d2-recomp/t3code-0a611284/build/w48-tbl-lookup/verify-qmm3g50p
```

The driver retains exact compiler commands, source SHA-256 identities and
logs in its manifest. Each of the six C-unit executions reports:

```text
runtime tbl: PASS (620 checks)
```

Both real-suite executions report:

```text
C named lookup: 24238 / 24238 per build; five patch stored-hash exceptions PASS
FROZEN: implementation/tests and real-table hashes; drift none
Ran 25 tests
OK
```

Wave2 reports `Ran 9 tests` / `OK`; guard reports
`repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)`.

Tracked entry points can also be run directly:

```sh
nice -n 10 python3 tests/glm_wave45/tbl_real_test.py
D2R_TBL_SANITIZE=1 ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 nice -n 10 python3 tests/glm_wave45/tbl_real_test.py
nice -n 10 python3 tests/glm_wave2/tbl_real_verify_test.py
python3 tools/repo_guard.py tree
```

Aggregate builds, boots, installs, original-engine reruns and git writes
were not performed. The original-engine grounding is the completed W47
research and root's independent rerun supplied in the brief. Re-running
its old sealed verifier against changed production files would intentionally
trip its historical source hash seal.

## Owner proposals

The W47 portable owner should update stale sdbm/extraction descriptions
and its real-corpus availability check to the frozen six-file directory.
Its imported authored fixture names, record counts, helper signatures and
harness protocol are preserved. Outbox carries this coordination request;
its file was not edited or executed into another lane's output directory.

Root should run the aggregate build when integrating and update current
format/roadmap claims as appropriate, without rewriting historical evidence.
The next useful task is wiring this proven reader into the language/text
consumer path, with separately scoped evidence for actual displayed text.
