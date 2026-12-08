#!/usr/bin/env python3
"""dataprofile.py — the dataHash policy + our frozen dataProfile (slice 3).

ADOPTION §9 Q9 asked: over compiled .bin tables or raw .txt? WHICH tables,
in WHICH order? How does a hosting process compute the hello gate's hash?

Slice 2 froze OUR answers (the proposal's item 3):

  * Source: the COMPILED corpus — the .bin output of `runtime/src/
    excel_compile.c` (ADOPTION §6: "dataHash = FNV over OUR COMPILED excel
    corpus"). Raw .txt would make the hash depend on file formatting, not
    on what the game actually consumes.
  * Table set + order: the 36-table registry in excel_compile.c's
    `k_schemas[]` (the tables the compiler instantiates — misc/weapons
    alias armor's column table but are three separate registry entries and
    three separate .bin outputs), in that array's (alphabetical) order.
  * Hash: FNV-1a-32 over each table's compiled .bin bytes concatenated in
    that order — exactly datahash.data_hash()'s chaining (slice 1 pinned
    the hash; this module finally pins the policy at the call site).
  * A hosting process computes it with `hash_corpus_dir()` over the
    directory holding the compiled .bin files, named `<table>.bin`.

Slice 3 tightens the dataProfile (the slice-3 proposal's item 1): the
MPQ-set/version fields the adoption owed all along (ADOPTION §6: "the
dataProfile naming the MPQ set + version") are PINNED now, and with them
the 1.14b-meets-1.14d policy. Ours:

    {"policy": "compiled-bin-v1", "tables": <int>, "bytes": <int>,
     "mpq": "lod-114d", "version": "1.14d"}

  `policy` names this document; `tables` the compiled-table count; `bytes`
  the total compiled bytes hashed; `mpq` the MPQ-set identity the corpus
  was compiled from (PROVENANCE_114D's manifests); `version` the patch_d2
  version that set pins. The profile is INFORMATIONAL for the gate — the
  admission decision is still hash equality (§1.7.1) — but mpq/version are
  what make a mismatch DIAGNOSABLE and the upgrade target NAMEABLE.

The 1.14b-meets-1.14d policy (`VERSION_POLICY`, our slice-3 decision): a
peer compiled from a different MPQ set or patch level is refused
`dataMismatch` — hash equality would refuse it anyway (different sources,
different .bin bytes), and the version leg refuses even a hypothetical
hash collision across sets. Refuse-by-default IS the wired behavior; the
upgrade path is deliberately OPERATOR-shaped, never in-product:

  1. the realm's dataMismatch refusal names its own mpq/version (the
     recompile target), via `gate_refusal()`;
  2. the operator recompiles the client corpus against the realm's MPQ
     set (the excel_compile pipeline; PROVENANCE_114D documents the 1.14d
     manifests) until hash AND profile agree;
  3. there is no auto-upgrade, no import flow, no version negotiation —
     a realm that moves MPQ sets fails every stale client CLOSED (the
     RECOMP_STATE provenance caveat, made into a gate).

Corpus reality (slice 3): `hash_corpus_dir()` hashes whatever directory
the caller names. `find_real_corpus()` probes the run-lane artifact paths
where excel_compile output lands (its test harness's BINS_DIR/OUT_DIR) and
returns a COMPLETE real corpus when one exists on this machine; when none
does — as on the slice-3 box — `fixture_corpus()` builds a synthetic
36-table corpus whose every byte is MARKED synthetic (the header line
names it, so no one can mistake it for game data; committing real
compiled tables would violate docs/LEGAL.md anyway).

Client identity (slice-2 item 4): `CLIENT_NAME` — frozen as "d2recomp"
(session.py sends it; d2o sends the documented "d2web"). The override knob
stays in start_connect() for tests, but our production identity is this
constant.

Stdlib only; no imports from any d2o artifact (clean-room, docs/LEGAL.md).
"""
from __future__ import annotations

from pathlib import Path

from .datahash import data_hash, ERROR_DATA_MISMATCH

# The compiled-corpus policy this module pins. Changing the table set, the
# order, or the source form changes this string AND every realm's hash.
PROFILE_POLICY = "compiled-bin-v1"

# Slice 3: the MPQ-set/version pins (ADOPTION §6's "the dataProfile naming
# the MPQ set + version"). These are the CANONICAL deployment's values —
# the 1.14d product target (RECOMP_STATE; the patch manifests of
# PROVENANCE_114D). A deployment compiled from a different set overrides
# them at hash_corpus_dir()/default_data_profile() and every peer must
# match what the realm declares — never the other way round.
PROFILE_MPQ_SET = "lod-114d"
PROFILE_VERSION = "1.14d"

# The 1.14b-meets-1.14d decision (slice 3): refuse by default; the upgrade
# path is the operator recompile named in the refusal (docstring above).
VERSION_POLICY = "refuse-by-default"

# The gate's refusal legs, in check order — first failure wins. Every leg
# answers the same pinned `dataMismatch` code (§1.7.1); the leg names WHY.
GATE_LEGS = ("hash", "policy", "mpq", "version")

# runtime/src/excel_compile.c k_schemas[] — the 36 registry entries, in
# array order (the compiler's own instantiation order; misc/weapons share
# armor's column table but compile to their own .bin outputs).
CANONICAL_TABLES = (
    "armor", "books", "compcode", "cubemain", "elemtypes", "events",
    "experience", "itemratio", "lvlmaze", "magicsuffix", "misscalc",
    "monai", "monequip", "monlvl", "monmode", "monplace", "monpreset",
    "monseq", "monstats2", "montype", "overlay", "properties", "setitems",
    "skillcalc", "skilldesc", "skills", "sounds", "states", "superuniques",
    "uniqueappellation", "uniqueitems", "uniqueprefix", "uniquesuffix",
    "uniquetitle", "misc", "weapons",
)


class CorpusError(ValueError):
    """The compiled-corpus directory does not satisfy the policy."""


def hash_corpus_dir(corpus_dir: Path | str, *,
                    tables: tuple = CANONICAL_TABLES,
                    mpq: str = PROFILE_MPQ_SET,
                    version: str = PROFILE_VERSION) -> tuple[str, dict]:
    """(dataHash, dataProfile) over a directory of compiled .bin tables.

    Strict: every canonical table must be present (a partial corpus would
    hash to something peers can never reproduce — refuse it at the source
    instead of at hello). Returns the 8-hex hash and the frozen profile,
    now naming the MPQ set + version the corpus was compiled from (the
    caller's deployment values; defaults are the canonical 1.14d pins).
    """
    corpus_dir = Path(corpus_dir)
    blobs = []
    total = 0
    missing = []
    for name in tables:
        path = corpus_dir / f"{name}.bin"
        try:
            blob = path.read_bytes()
        except OSError:
            missing.append(name)
            continue
        blobs.append(blob)
        total += len(blob)
    if missing:
        raise CorpusError(
            f"{corpus_dir}: compiled corpus incomplete, missing "
            f"{len(missing)}/{len(tables)}: {missing[:8]}")
    return data_hash(blobs), {"policy": PROFILE_POLICY, "tables": len(blobs),
                              "bytes": total, "mpq": mpq,
                              "version": version}


def default_data_profile(*, tables: int = 0, bytes_: int = 0,
                         mpq: str = PROFILE_MPQ_SET,
                         version: str = PROFILE_VERSION) -> dict:
    """The profile a client sends when it has no compiled corpus of its own
    (tests, thin drivers): the frozen schema, zero counts. The gate stays
    the dataHash; the profile is never validated against the hash."""
    return {"policy": PROFILE_POLICY, "tables": tables, "bytes": bytes_,
            "mpq": mpq, "version": version}


# ---------------------------------------------------------------------------
# The hello gate over the whole profile (slice 3)
# ---------------------------------------------------------------------------

def mismatch_leg(realm_hash: str, realm_profile: dict, client_hash: str,
                 client_profile: dict) -> str | None:
    """The first failing gate leg, or None when the client is admitted.

    The gate legs, in order: the dataHash equality (§1.7.1 — the admission
    decision proper), then the profile's policy string, then the MPQ-set
    and version identities (the 1.14b-meets-1.14d refusal — belt and
    braces over the hash, so a profile that NAMES a different set can
    never ride a coincidental hash match). Missing profile fields fail
    their leg: the realm refuses what it cannot read.
    """
    if client_hash != realm_hash:
        return "hash"
    if client_profile.get("policy") != realm_profile.get("policy"):
        return "policy"
    if client_profile.get("mpq") != realm_profile.get("mpq"):
        return "mpq"
    if client_profile.get("version") != realm_profile.get("version"):
        return "version"
    return None


def gate_refusal(leg: str, realm_profile: dict) -> tuple[str, str]:
    """(code, msg) for a refused leg — the operator-facing upgrade target.

    The msg names the realm's own mpq/version so the recompile target is
    on screen at the moment of refusal (the import-prompt analog; there is
    deliberately no in-product upgrade path, VERSION_POLICY above).
    """
    if leg not in GATE_LEGS:
        raise ValueError(f"unknown gate leg {leg!r}")
    msg = (f"compiled corpus differs ({leg}); realm corpus is "
           f"mpq={realm_profile.get('mpq')!r} "
           f"version={realm_profile.get('version')!r} — recompile against "
           f"the realm's MPQ set until dataHash and profile agree")
    return ERROR_DATA_MISMATCH, msg


# ---------------------------------------------------------------------------
# Corpus reality: real run-lane artifacts, else the marked fixture (slice 3)
# ---------------------------------------------------------------------------

# Where excel_compile's outputs land, per its acceptance harness
# (runtime/src/excel_compile_test.c: BINS_DIR then OUT_DIR), relative to
# the repository root. Probed read-only, in this order.
REAL_CORPUS_CANDIDATES = (
    "build/glm2-txtbin/acceptance-run",
    "build/glm2-txt-bin/run-001/bins",
)

# The synthetic fixture's marker: the FIRST LINE of every fixture .bin, in
# every consumer's face. A fixture corpus must never be mistakable for
# game data (and real compiled tables are legal to hash at runtime only —
# they must never be committed, docs/LEGAL.md).
FIXTURE_MARKER = b"## synthetic fixture corpus - NOT game data"


def _corpus_complete(corpus_dir: Path, *,
                     tables: tuple = CANONICAL_TABLES) -> bool:
    return all((corpus_dir / f"{name}.bin").is_file() for name in tables)


def find_real_corpus(root: Path | str | None = None, *,
                     tables: tuple = CANONICAL_TABLES) -> Path | None:
    """The first run-lane artifact directory holding a COMPLETE canonical
    corpus (excel_compile output), or None. Read-only probing: absence is
    the caller's signal to fall back to fixture_corpus() — the finder
    never fabricates and never builds anything."""
    base = Path(root) if root is not None else Path(__file__).parents[2]
    for candidate in REAL_CORPUS_CANDIDATES:
        corpus_dir = base / candidate
        if _corpus_complete(corpus_dir, tables=tables):
            return corpus_dir
    return None


def fixture_corpus(dir_path: Path | str, tag: str = "fixture", *,
                   tables: tuple = CANONICAL_TABLES,
                   repeat: int = 8) -> Path:
    """A synthetic compiled corpus, MARKED in its bytes: one .bin per
    canonical table, deterministic contents derived from (tag, table) —
    two tags never hash equal. NOT excel_compile output and NOT game data;
    every file opens with FIXTURE_MARKER so the marking survives any
    copying. This is the end-to-end stand-in when no run lane has left a
    real corpus on this machine (find_real_corpus() above)."""
    dir_path = Path(dir_path)
    dir_path.mkdir(parents=True, exist_ok=True)
    for name in tables:
        body = (f"{tag}:{name}\n".encode() * (1 + len(name) % 7))[: 64 * repeat]
        (dir_path / f"{name}.bin").write_bytes(FIXTURE_MARKER + b"\n" + body)
    return dir_path


if __name__ == "__main__":
    import tempfile
    assert len(CANONICAL_TABLES) == 36, len(CANONICAL_TABLES)
    # k_schemas[] order: alphabetical for the 34 standalone tables, then the
    # three alias entries (misc/weapons share armor's column table) appended
    # at the end — exactly as the C array pins them.
    assert CANONICAL_TABLES[:34] == tuple(sorted(CANONICAL_TABLES[:34]))
    assert CANONICAL_TABLES[34:] == ("misc", "weapons")
    with tempfile.TemporaryDirectory() as tmp:
        corpus = fixture_corpus(Path(tmp) / "marked", "selfcheck")
        assert (corpus / "armor.bin").read_bytes().startswith(FIXTURE_MARKER)
        digest, profile = hash_corpus_dir(corpus)
        assert len(digest) == 8 and int(digest, 16) >= 0
        assert profile == {"policy": PROFILE_POLICY, "tables": 36,
                           "bytes": sum(
                               len((corpus / f"{n}.bin").read_bytes())
                               for n in CANONICAL_TABLES),
                           "mpq": PROFILE_MPQ_SET,
                           "version": PROFILE_VERSION}
        # The policy pins WHICH byte stream is hashed. (data_hash is FNV
        # over the concatenation — slice 1 — so only a different total
        # stream changes the digest; the canonical order is what makes
        # every peer derive the same stream from the same corpus.)
        fixture_corpus(corpus, "other")
        digest2, _ = hash_corpus_dir(corpus)
        assert digest2 != digest
        # The mpq/version corpus dirs must exist for real corpora (absent
        # here — the finder returns None and callers fall back).
    assert find_real_corpus(root=Path(tempfile.gettempdir())) is None
    # The gate: hash legs and identity legs, in order.
    realm_h, realm_p = "0badc0de", default_data_profile()
    assert mismatch_leg(realm_h, realm_p, "0badc0de", realm_p) is None
    assert mismatch_leg(realm_h, realm_p, "deadbeef", realm_p) == "hash"
    assert mismatch_leg(realm_h, realm_p, realm_h,
                        {**realm_p, "policy": "x"}) == "policy"
    assert mismatch_leg(realm_h, realm_p, realm_h,
                        {**realm_p, "mpq": "lod-114b"}) == "mpq"
    assert mismatch_leg(realm_h, realm_p, realm_h,
                        {**realm_p, "version": "1.14b"}) == "version"
    assert mismatch_leg(realm_h, realm_p, realm_h, {}) == "policy"
    assert VERSION_POLICY == "refuse-by-default"
    code, msg = gate_refusal("version", realm_p)
    assert code == "dataMismatch" and "1.14d" in msg
    assert default_data_profile() == {"policy": PROFILE_POLICY, "tables": 0,
                                      "bytes": 0, "mpq": PROFILE_MPQ_SET,
                                      "version": PROFILE_VERSION}
    print("dataprofile: self-check ok "
          f"({len(CANONICAL_TABLES)} canonical tables, "
          f"policy {PROFILE_POLICY!r}, mpq {PROFILE_MPQ_SET!r}, "
          f"version {PROFILE_VERSION!r}, {VERSION_POLICY})")
