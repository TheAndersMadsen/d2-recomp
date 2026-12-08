# Save boundary results — w25-save-boundaries

2026-10-07: **PASS**, bounded authored public-API regression on frozen runtime
inputs. No runtime correction demonstrated; runtime and headers are unchanged.

## Coverage and interpretation

`tests/astra_wave25/save_boundary_test.c` constructs one 1024-byte expansion
save using the public writer and an authored one-code item database. Every
main/corpse/mercenary/golem container has an extended parent and socket child,
each with a property allocation; a character stat exercises earlier ownership.
No proprietary table, binary, fixture, save, or generated game bytes are used.
An independent arithmetic checksum oracle seals inputs and checks the public
checksum implementation. Positive controls require byte-exact roundtrip,
container counts, property counts, and parent/child ownership indexes.

The 1728 parse calls per lane cover:

- All 259 proper body prefixes, from exactly the 765-byte full header through
  the last byte before completion. Each receives corrected size/checksum so
  header verification cannot mask the structural truncation. Exact-sized heap
  input allocations make the advertised end visible to ASan.
- Eight item tags, including all socket children, and four container tags.
  Invalid item tags return `ERR_ITEM`; invalid container tags return `ERR_MAGIC`.
- Unknown socket-child codes in all four containers: opt-in unknown-item policy
  rejects under either header mode, while legacy and flags=0 parse and roundtrip.
- Main/corpse-inner/mercenary list counts above the 8192 cap, the supported
  corpse-count bound, and the golem presence flag bound.
- Checksum corruption, declared size zero/one short/one long/UINT32_MAX,
  one trailing byte, and the byte immediately below the full-header minimum.

Structural cases run legacy `parse`, `parse_ex(flags=0)`, and
`parse_ex(REJECT_UNKNOWN_ITEMS)`, each with strict=0 and strict=1. Header checksum
and size mismatches reject under strict mode and remain accepted under lenient
oracle mode. Trailing bytes are rejected only under strict mode. Truncation
assertions accept only the two structural EOF errors, not an arbitrary failure.

**Failure does not mean an empty output under the current public contract.**
The API returns an error with a freeable, potentially partially populated document.
The test never consumes such an output as an accepted save. It exercises 1643
failed parses retaining allocations per lane, then calls `d2r_d2s_free` twice
and checks all ownership roots/counts are cleared. Sanitizers report no leaks
or invalid access. An atomic zero-output-on-error guarantee is neither documented
nor claimed, and should not be imposed accidentally by callers or future tests.

## Verification

Read fleet rules, wave24/25 rosters, strict-policy and bundle completion reports,
public headers, itemdb contract and existing authored tests. No AGENTS.md was
found in the task tree or checked logical parent paths. Inherited dirty work was
preserved. Inputs were copied once to a unique private directory; one `nice -n 10`
compiler ran at a time. C11 `-Wall -Wextra -Werror -g -O1` in every lane;
sanitizer lanes add `-fsanitize=address,undefined -fno-omit-frame-pointer` with
`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`.

Exact executed final verification command:

```sh
python3 build/w25-save-boundaries/verify.py
```

Expanded compiler/run commands and outputs are retained in
`build/w25-save-boundaries/run-maofyiar/verify-cqivqhnm/verify.log`.
Each of GCC plain, GCC sanitizer, Clang plain and Clang sanitizer printed:

```text
save_boundary: 1024 bytes, 259 body prefixes, 1728 parses, 1643 partial failures cleaned, 6126 checks, 0 failures
```

Final verifier output:

```text
frozen input drift: 0
live input drift: 0
VERIFY: PASS (GCC/Clang plain + ASan/UBSan)
```

Promotion compared the published source byte-for-byte with the tested snapshot:
`Promotion byte equality: PASS`. Published test SHA256:
`1ba957d5317d7d6ad50f575e57e093e7d562cd670f532adc7ba2f7fbf3d14548`.
The retained runner now reads the published source for reruns.

Additional executed command:

```sh
python3 tools/repo_guard.py tree
```

```text
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

An early private draft expected `ERR_MAGIC` for item tags and failed 48
assertions. Source review confirmed the public item error category `ERR_ITEM`;
the assertion was corrected. No runtime edit or relaxed nonzero-only assertion
was used to obtain the final result.

Frozen SHA256 inputs:

```text
4f58604dfbb8542de539e3c38f3eeba8ea3b8c504878efdb9fc9d08aa5f71894  runtime/src/d2s.c
7bf23d3f8d619b12659dc70d62bfa832df508a4929b154ff6de17ddf9264a728  runtime/src/d2s_itemdb.c
d194ab8a0a6f9260429a120b7ea92d80c691d208577bdc473703ed308f26ebf2  runtime/include/d2r/d2s.h
7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac  runtime/include/d2r/d2s_itemdb.h
```

## Reproduction without retained private artifacts

This focused recipe freezes current inputs and runs the same four lanes without
private assets or canonical builds. It is an alternative to the executed retained
runner above; source hashes should be compared before attributing a rerun to this
snapshot.

```sh
set -eu
mkdir -p build/w25-save-boundaries
save_run=$(mktemp -d build/w25-save-boundaries/recheck-XXXXXX)
mkdir -p "$save_run/include/d2r"
cp runtime/include/d2r/d2s.h runtime/include/d2r/d2s_itemdb.h "$save_run/include/d2r/"
cp runtime/src/d2s.c runtime/src/d2s_itemdb.c tests/astra_wave25/save_boundary_test.c "$save_run/"
sha256sum "$save_run"/*.c "$save_run"/include/d2r/*.h
for cc in gcc clang; do
    for lane in plain sanitizer; do
        san_flags=
        if [ "$lane" = sanitizer ]; then
            san_flags='-fsanitize=address,undefined -fno-omit-frame-pointer'
        fi
        nice -n 10 "$cc" -std=c11 -Wall -Wextra -Werror -g -O1 $san_flags \
            -I"$save_run/include" "$save_run/save_boundary_test.c" \
            "$save_run/d2s.c" "$save_run/d2s_itemdb.c" -o "$save_run/$cc-$lane"
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
        UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 "$save_run/$cc-$lane"
    done
done
```

## Limits and next step

Socket coverage means children nested in a container's parent item, matching the
public single-level item-tree representation. Arbitrary recursive socket trees,
all optional-field combinations, allocation-failure injection, maximum-sized valid
lists, and multi-gigabyte buffers are not covered. This is a bounded correctness
regression, not fuzzing, exploit work, or proof of complete malformed-input safety.
The writer supplies positive fixtures, so roundtrip alone is not an independent
format oracle. No real saves, 335-byte initial-save handling, full bundle rerun,
full aggregate, game/canonical builds, Apple/device validation, or gameplay claim.

No corrective runtime proposal is justified by these results. A build owner may
register this self-contained test with the two-source link set shown above; until
then it is manual coverage. Keep consumers gated on `D2R_D2S_OK` and free the
output on failure. No git writes, installations, nested agents or schedules.
