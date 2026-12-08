# Sealed SaveHero full-parser verification

Both sealed w24-world-play 980-byte saves are accepted by the current full
parser with the verified 1.14b TXT bundle. Legacy `d2r_d2s_parse`,
`parse_ex(flags=0)`, and `parse_ex(REJECT_UNKNOWN_ITEMS)` all return OK in
both header-strictness modes. Each serializes to its exact original bytes,
without checksum repair. No rejection or correctness defect was found;
no runtime fix or synthetic regression fixture is justified by this sample.

## Inputs and confinement

The exact originals are under `build/w24-world-play/run-3fneosm3/`:

- First: `frozen/build/state4/files/Diablo II/Save/SaveHero.d2s`, SHA256
  `be543a0e25c662ef2fb4c3fe88fea8c535e7db847c5c53c4e17584f623bda812`.
- Second: `frozen/build/state6/files/Diablo II/Save/SaveHero.d2s`, SHA256
  `e769d3235ecbd45759e18853bef0bd7c52e61fe27d6aa0c6c1adc7862bdea6a8`.

Each original matches its entry in the retained `artifact-seal.json` and
its attempt4/attempt6 sandbox counterpart byte for byte. The runner copies
only these generated saves into its unique ignored directory, chmod 0444,
and the C probe opens them `rb`. Re-serialization occurs in memory only.
Originals and copies are hashed again after execution. No user saves,
new gameplay, canonical builds, registry changes or runtime writes occur.

All five tables are private copies from the retained w23-save-bundle
snapshot, independently size/SHA256-checked against
[the verified manifest](../../metadata/assets/d2s_114b_tables.json).
The exact target executable is also size/SHA256-checked (six matches).
This reuses the [established installer provenance](../reversing/D2S_114B_TABLE_MANIFEST.md);
it does not independently repeat archive extraction or publisher validation.
The database contains 659 item codes and the schema 359 stat definitions.

## Measurements

For both saves, independent byte-offset header reads and a separate Python
rotate/add checksum implementation confirm SaveHero, class 4 (Barbarian),
level 1, version-96 parser verification and 980 bytes. Checksums are
`6723dfa5` (first) and `62df9d80` (second), matching the stored values and
C parser computation.

A separate Python bit reader uses CSV `CSvBits` to walk the character-stat
section, independently finding 11 stats, level-stat 1, skills at byte 803,
and the main item-list header at byte 835 declaring eight top-level items.
The parsed item array contains eight items, each without socket children:
four `hp1`, `tsc`, `isc`, `hax`, `buc`. Every lookup succeeds under every
policy. The terminal section at byte 971, zero mercenary id, and empty
golem flag agree with parsed corpse/mercenary/golem item counts of zero.
This independent count check validates the list header and empty tail;
it is not a second complete item decoder.

The two files differ at 14 byte offsets: 12–15 (checksum), 48–49
(timestamp), and 842/856/870/884/898/912/926/949 (one flag byte per item).
Each item-byte XOR is 0x20: item-relative bit 29, called `picked_up` by the
current parser, changes from 1 to 0. Timestamps are 1791399009 and
1791399231. All other bytes match. This identifies stored differences;
it does not establish why the game changes the flag or its gameplay meaning.

## Reproduction and evidence

Run from the worktree root, with retained private artifacts available:

```sh
python3 build/w28-real-save/verify.py
python3 tools/repo_guard.py tree
git diff --check -- tests/astra_wave28/real_save_probe.c docs/fleet/REAL_SAVE_PARSE.md docs/fleet/status/w28-real-save.md docs/fleet/outbox/w28-real-save.md
```

The private verifier freezes the current source and headers before invoking
one `nice -n 10` compiler at a time. Both GCC and Clang use C11, O1,
`-Wall -Wextra -Werror`. Its exact expanded commands and final output are
in `build/w28-real-save/verify-final.log`. Final evidence is
`build/w28-real-save/run-i3x9y4s1/`, including `inputs.json`, read-only
inputs and complete `gcc.log`/`clang.log`. Earlier exploratory output is
preserved separately in `run-c8_wgsgp/`.

Actual final output excerpts:

```text
Manifest target + tables: 6/6 verified
Cross-save: 14 differing bytes; checksum4, timestamp2, picked_up bit in all8 items
gcc: 12/12 full parses, header comparisons and byte-exact roundtrips PASS; 8 top-level items per parse
clang: 12/12 full parses, header comparisons and byte-exact roundtrips PASS; 8 top-level items per parse
Original saves and live source drift: 0
Frozen drift: 0
repo_guard: clean — no Blizzard binaries/assets tracked (0 violations)
```

The diff check exits 0 with no output. Twelve cases per compiler comprise
two saves × two header modes × three API/policy choices. The probe returns
nonzero for any parse failure, header mismatch or roundtrip mismatch; the
private runner additionally asserts the expected complete counts and all
24 successful roundtrips. No serializer checksum repair masks differences.

Frozen runtime SHA256s:

- `d2s.c`: `4f58604dfbb8542de539e3c38f3eeba8ea3b8c504878efdb9fc9d08aa5f71894`
- `d2s_itemdb.c`: `7bf23d3f8d619b12659dc70d62bfa832df508a4929b154ff6de17ddf9264a728`
- `d2s.h`: `d194ab8a0a6f9260429a120b7ea92d80c691d208577bdc473703ed308f26ebf2`
- `d2s_itemdb.h`: `7c6e5a76c48bdd96432cb69b6ccf55d8efe8e5904811a31353327ad7469a08ac`

## Limits and ownership

This closes full-parser acceptance only for these two game-produced saves
of the same level-1 character. It does not establish broader save-format
coverage, quest semantics, combat persistence or deterministic replay.
The historical 335-byte initial-save distinction remains unchanged.

The [w24 handoff](status/w24-world-play.md) still proves only files-based
reload with a fresh registry; its full-state replay failed before guest
execution. These parser results do not upgrade registry/settings persistence
or the boot runner's `strict=false` guest-exit classification.
w26-registry-reload retains sole boot/canonical ownership. w26-build-finish
owns build rules and aggregate checks; no duplicate aggregate was run here.
The source probe contains no proprietary byte fixture. All save/table bytes,
frozen sources, logs and compiler outputs remain in ignored `build/`.
