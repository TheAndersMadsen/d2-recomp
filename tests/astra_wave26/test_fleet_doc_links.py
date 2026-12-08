#!/usr/bin/env python3
"""w26-doc-links — link check for wave23-25 owned deliverable docs.

Scope is the wave23-25 roster "Owned:" deliverable docs only, NOT the whole
repository corpus. Readonly: never writes inside the repository (synthetic
tests use tempdirs; an optional snapshot is written only to a caller-supplied
--out directory, which belongs under the gitignored build/ tree).

Reuse: the markdown-link tier is driven through the existing wave15 checker
`tools/check_doc_links.py` (imported, not duplicated), so inline/reference
links, fragment anchors, URL skipping and private-root classification behave
exactly like the accepted w15 tool. This module adds what that tool lacks:

  * corpus scoping (a fixed roster list instead of a whole-tree walk),
  * a conservative backticked path-mention tier, which distinguishes
    - references to explicitly private artifacts (build/, priv/, reference/,
      out/, .git/, ghidra-proj*): these are ALLOWED to appear and vanish and
      are never "broken", only recorded (present/absent at snapshot time),
    - tracked-path mentions that do not resolve: reported as findings that
      must be acknowledged here (with per-finding classification) before the
      suite stays green; new unacknowledged misses fail the test,
  * corpus integrity: roster deliverable docs must exist, except entries
    explicitly declared in-flight (owner status says not READY yet),
  * "current reference" suggestions: for a missing tracked path, where the
    same basename lives today (bounded walk, private roots excluded).

Exit codes (CLI mode): 0 clean, 1 operational error, 2 findings.
Run: python3 tests/astra_wave26/test_fleet_doc_links.py
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import secrets
import sys
import tempfile
import time
import unittest
from pathlib import Path, PurePosixPath

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents] if (p / "tools" / "check_doc_links.py").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit("test_fleet_doc_links: cannot locate tools/check_doc_links.py above %s" % HERE)

sys.dont_write_bytecode = True  # do not dirty tools/__pycache__ from a test run
sys.path.insert(0, str(ROOT / "tools"))

import check_doc_links as cdl  # noqa: E402  (reuse, not duplicate)

TOOL_REL = "tools/check_doc_links.py"
TEST_REL = "tests/astra_wave26/test_fleet_doc_links.py"

# --------------------------------------------------------------------------
# Corpus: wave23-25 roster "Owned:" deliverable docs (deduplicated).
# Owners verbatim from docs/FLEET_WAVE23.md, FLEET_WAVE24.md, FLEET_WAVE25.md
# plus docs/fleet/status/w23-bink-lifecycle.md (its roster entry said
# "own tests/docs"; the status file names the doc).
# --------------------------------------------------------------------------

CORPUS_DOCS = {
    # wave 23
    "docs/reversing/D2S_BUNDLE_ACCEPTANCE.md": "w23-save-bundle",
    "docs/reversing/SEH_INTEGRATION.md": "w23-seh-integrate",
    "docs/reversing/BUILD_GAME.md": "w23-overlay-build",
    "docs/reversing/D2S_ITEMDB.md": "w23-save-doccounts",
    "docs/fleet/SAVE_ITEMDB_VERIFICATION.md": "w23-save-doccounts",
    "docs/fleet/APPLE_IDENTITY_VALIDATION.md": "w23-apple-identity",
    "docs/reversing/CINE_BINDING.md": "w23-bink-lifecycle",
    # wave 24
    "docs/reversing/MEMORY_RECOVERY.md": "w24-memory-recovery",
    "docs/reversing/D2S_INITIAL.md": "w24-initial-save",
    "docs/reversing/DRLG_HARNESS.md": "w24-map-original, w25-map-second-patch",
    "docs/reversing/CINE_FRAME_ABI.md": "w24-bink-frames",
    "docs/fleet/RECOVERY_MANIFEST.md": "w24-overlay-manifest",
    "docs/reversing/adapters/IOCP.md": "w24-iocp-source-doc",
    "docs/reversing/adapters/KERNEL32_FILES.md": "w24-iocp-source-doc",
    "docs/fleet/TEST_REGISTRATION_GAPS.md": "w24-test-catalogue",
    # wave 25
    "docs/fleet/AUDIO_INTEGRATION_GAPS.md": "w25-audio-check",
    "docs/fleet/DISPATCH_INTEGRATION_GAPS.md": "w25-dispatch-check",
    "docs/fleet/SAVE_BOUNDARY_RESULTS.md": "w25-save-boundaries",
    "docs/fleet/SESSION_COMPLETION_RESULTS.md": "w25-session-check",
    "docs/BUILD.md": "w25-build-lanes",
    "docs/fleet/FLEET_STATUS.md": "w25-build-lanes",
    "docs/fleet/PROGRESS_IMAGES.md": "w25-progress-gallery",
    "docs/fleet/COMMIT_INVENTORY_W25.md": "w25-commit-inventory",
    "docs/fleet/PUBLIC_HEADER_VERIFICATION.md": "w25-cpp-fail-closed",
    "docs/reversing/CINE_PIXEL_ABI.md": "w25-bink-packing",
}

# Roster-owned deliverable docs whose owner status still says in progress.
# Absence is expected and is not a broken reference; if a doc lands it simply
# starts being scanned (no gate failure). Empty as of the frozen snapshot:
# docs/reversing/CINE_PIXEL_ABI.md (w25-bink-packing) landed 2026-10-07 while
# this checker was being built; its status file now says done/READY, so it
# was promoted into CORPUS_DOCS.
IN_FLIGHT_DOCS: dict[str, str] = {}

# Tracked-path mention misses that are already classified. The real-corpus
# gate is monotone: any NEW unacknowledged miss fails; a miss that a peer
# fixes just disappears (subset still holds). Keys are repo-relative paths
# exactly as written in the docs; values carry the classification evidence.
ACKNOWLEDGED_MENTION_MISSES = {
    "platform/apple/cmake/game_identity.json.in": {
        "sites_doc": "docs/fleet/APPLE_IDENTITY_VALIDATION.md",
        "classification": (
            "stale proposal path: the 'CMake integration proposal' section "
            "names a NEW template that was never created; the realized file "
            "landed at platform/apple/game_identity.json.in (wave24 roster, "
            "w24-apple-identity-wire). Proposal prose, not an existence claim."
        ),
        "current_reference": "platform/apple/game_identity.json.in",
        "action": "owner w23-apple-identity is terminal; fix belongs to root or a reopened doc owner",
    },
    "platform/host/drlg_harness.c": {
        "sites_doc": "docs/reversing/DRLG_HARNESS.md",
        "classification": (
            "intentional absence statement: the same paragraph says the native "
            "C harness 'remains a private draft; platform/host/drlg_harness.c "
            "has not been promoted'. The mention is the documented absence, "
            "not a broken reference."
        ),
        "current_reference": None,
        "action": "none; doc is correct as written",
    },
    "platform/host/w31_negative_missing_impl.c": {
        "sites_doc": "docs/fleet/PUBLIC_HEADER_VERIFICATION.md",
        "classification": (
            "intentional absence statement (negative control): ledger row E "
            "feeds the missing-sources control with a closure entry that must "
            "never exist ('never published'); the row's recorded verdict is "
            "prereq FAIL. The mention is the control's documented absence, "
            "not a broken reference."
        ),
        "current_reference": None,
        "action": "none; doc is correct as written",
    },
    "platform/host/w36_negative_missing_impl.c": {
        "sites_doc": "docs/fleet/PUBLIC_HEADER_VERIFICATION.md",
        "classification": (
            "intentional absence statement (negative control): ledger row H "
            "feeds the missing-sources control with a closure entry that must "
            "never exist ('never published', w36 FFmpeg-dependency control); "
            "the row's recorded verdict is prereq FAIL. The mention is the "
            "control's documented absence, not a broken reference."
        ),
        "current_reference": None,
        "action": "none; doc is correct as written",
    },
    "platform/host/w39_negative_missing_impl.c": {
        "sites_doc": "docs/fleet/PUBLIC_HEADER_VERIFICATION.md",
        "classification": (
            "intentional absence statement (negative control): ledger row L "
            "feeds the missing-sources control with a closure entry that must "
            "never exist ('never published', w39); the row's recorded verdict "
            "is prereq FAIL. The mention is the control's documented absence, "
            "not a broken reference."
        ),
        "current_reference": None,
        "action": "none; doc is correct as written",
    },
}

# --------------------------------------------------------------------------
# Mention-tier classification (conservative, bounded, documented).
# --------------------------------------------------------------------------

CODE_SPAN = re.compile(r"`[^`\n]*`")
PLACEHOLDER = re.compile(r"[<>*]|\$\{|\.\.")
TRACKED_EXT = re.compile(r"\.(md|c|h|py|sh|json|yml|yaml|txt|in|cmake)$")
TRACKED_ROOTS = (
    "docs/", "tools/", "tests/", "runtime/", "platform/", "metadata/",
    "third_party/", ".github/",
)
BRACE_GROUP = re.compile(r"\{([^{}]*)\}")
BRACE_CAP = 16  # expansion bound: larger shorthands are recorded, not checked


def expand_braces(token: str) -> list[str] | None:
    """Single-level {a,b} expansion; None when not a bounded, parseable pattern."""
    if "{" not in token:
        return [token]
    groups = BRACE_GROUP.findall(token)
    if not groups or any("," not in g for g in groups):
        return None
    out = [token]
    for g in groups:
        out = [e.replace("{" + g + "}", alt) for e in out for alt in g.split(",")]
        if len(out) > BRACE_CAP:
            return None
    if any("{" in e or "}" in e for e in out):
        return None  # nested braces survived one pass: pattern, not a path
    return out


def classify_mention(token: str) -> tuple[str, str]:
    """Return (bucket, path_part). Buckets: private/tracked/ignored."""
    tok = token.strip()
    if not tok or " " in tok or tok.endswith("/") or tok.startswith("~"):
        return "ignored", ""
    if PLACEHOLDER.search(tok):
        return "ignored", ""
    path_part = tok.split("#", 1)[0]
    if not path_part:  # pure fragment span
        return "ignored", ""
    top = path_part.split("/", 1)[0]
    if top in cdl.PRIVATE_DIRS or top.startswith(cdl.PRIVATE_PREFIXES):
        return "private", path_part
    if path_part.startswith(TRACKED_ROOTS) and TRACKED_EXT.search(path_part):
        return "tracked", path_part
    return "ignored", ""


def iter_code_spans_outside_fences(text: str):
    """(lineno, token) for inline code spans, skipping fenced blocks.

    Fence toggling mirrors tools/check_doc_links.py exactly (same FENCE
    regex, same marker rule) so both tiers agree on what prose is.
    """
    in_fence = False
    fence_marker = ""
    for lineno, raw in enumerate(text.splitlines(), 1):
        f = cdl.FENCE.match(raw)
        if f:
            marker = f.group(1)
            if not in_fence:
                in_fence, fence_marker = True, marker[0] * 3
            elif marker[0] == fence_marker[0]:
                in_fence = False
            continue
        if in_fence:
            continue
        for m in CODE_SPAN.finditer(raw):
            yield lineno, m.group(0)[1:-1]


def sha256_of(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def suggest_current(root: Path, missing_rel: str, cap: int = 8) -> list[str]:
    """Bounded same-basename search in the tracked tree (private roots skipped)."""
    base = PurePosixPath(missing_rel).name
    hits: list[str] = []
    seen = 0
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(
            d for d in dirnames
            if d not in cdl.PRIVATE_DIRS and not d.startswith(cdl.PRIVATE_PREFIXES)
        )
        for name in sorted(filenames):
            seen += 1
            if seen > cdl.MAX_FILES_DEFAULT:
                return hits  # bounded
            if name == base and len(hits) < cap:
                p = Path(dirpath) / name
                try:
                    if p.stat().st_size <= cdl.MAX_FILE_BYTES_DEFAULT:
                        hits.append(p.relative_to(root).as_posix())
                except OSError:
                    pass
    return hits


# --------------------------------------------------------------------------
# Corpus checker
# --------------------------------------------------------------------------


class CorpusResult:
    def __init__(self) -> None:
        self.corpus_missing: list[str] = []
        self.inflight_missing: list[str] = []
        self.inflight_present: list[str] = []
        self.scanned: list[str] = []
        self.markdown_checker: cdl.Checker | None = None  # reuse: the w15 Checker itself
        self.private_mentions: dict[str, list[str]] = {}  # token -> ["doc:line (present|absent)"]
        self.tracked_ok_mentions: dict[str, list[str]] = {}
        self.tracked_misses: dict[str, list[str]] = {}
        self.pattern_mentions: dict[str, list[str]] = {}
        self.ignored_mentions = 0

    def as_dict(self, root: Path) -> dict:
        mk = self.markdown_checker
        return {
            "root": str(root),
            "utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
            "python": sys.version.split()[0],
            "tool_sha256": sha256_of(ROOT / TOOL_REL),
            "test_sha256": sha256_of(ROOT / TEST_REL),
            "corpus_missing": self.corpus_missing,
            "inflight_missing": self.inflight_missing,
            "inflight_present": self.inflight_present,
            "scanned_docs": self.scanned,
            "markdown": {
                "links_total": mk.links_total,
                "ok": sorted(f"{l.where}: ({l.target})" for l in mk.ok),
                "broken": sorted(f"{l.where}: ({l.target}) {l.note}".strip() for l in mk.broken),
                "skip_urls": sorted(f"{l.where}: ({l.target})" for l in mk.skip_urls),
                "skip_private": sorted(f"{l.where}: ({l.target})" for l in mk.skip_private),
                "skip_external": sorted(f"{l.where}: ({l.target})" for l in mk.skip_external),
                "url_by_scheme": mk.url_by_scheme,
            },
            "mentions": {
                "private": {k: sorted(v) for k, v in sorted(self.private_mentions.items())},
                "tracked_ok": {k: sorted(v) for k, v in sorted(self.tracked_ok_mentions.items())},
                "tracked_misses": {
                    k: sorted(v) for k, v in sorted(self.tracked_misses.items())
                },
                "patterns": {k: sorted(v) for k, v in sorted(self.pattern_mentions.items())},
                "ignored_count": self.ignored_mentions,
            },
        }


class CorpusChecker:
    """Scoped, readonly link check for a fixed corpus of markdown docs."""

    def __init__(self, root: Path, corpus: dict[str, str] | None = None,
                 inflight: dict[str, str] | None = None) -> None:
        self.root = root
        self.corpus = dict(corpus if corpus is not None else CORPUS_DOCS)
        self.inflight = dict(inflight if inflight is not None else IN_FLIGHT_DOCS)

    def check(self) -> CorpusResult:
        res = CorpusResult()
        for rel in sorted(self.corpus):
            if not (self.root / rel).is_file():
                res.corpus_missing.append(rel)
            else:
                res.scanned.append(rel)
        for rel in sorted(self.inflight):
            (res.inflight_present if (self.root / rel).is_file() else res.inflight_missing).append(rel)

        # Markdown tier: drive the existing w15 Checker over corpus docs only.
        mk = cdl.Checker(self.root)
        res.markdown_checker = mk
        scanable = res.scanned + res.inflight_present
        for rel in scanable:
            mk.check_md(self.root / rel, rel)

        # Mention tier.
        for rel in scanable:
            text = (self.root / rel).read_text(encoding="utf-8", errors="replace")
            for lineno, token in iter_code_spans_outside_fences(text):
                expansions = expand_braces(token.strip())
                if expansions is None:  # unbounded/unparseable shorthand: record, don't guess
                    res.pattern_mentions.setdefault(token.strip(), []).append(f"{rel}:{lineno}")
                    continue
                for cand in expansions:
                    bucket, path_part = classify_mention(cand)
                    if bucket == "ignored":
                        res.ignored_mentions += 1
                    elif bucket == "private":
                        state = "present" if (self.root / path_part).exists() else "absent"
                        res.private_mentions.setdefault(path_part, []).append(
                            f"{rel}:{lineno} ({state})"
                        )
                    else:
                        target = self.root / path_part
                        book = (
                            res.tracked_ok_mentions if target.exists() else res.tracked_misses
                        )
                        book.setdefault(path_part, []).append(f"{rel}:{lineno}")
        return res


# --------------------------------------------------------------------------
# Synthetic self-tests (tempdir trees; prove the classification contract)
# --------------------------------------------------------------------------


class CheckerTestBase(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory(prefix="w26_doc_links_")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "repo"
        self.root.mkdir()

    def write(self, relpath: str, text: str) -> Path:
        p = self.root / relpath
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")
        return p

    def check(self, corpus: dict[str, str], inflight: dict[str, str] | None = None) -> CorpusResult:
        return CorpusChecker(self.root, corpus, inflight or {}).check()


class ReuseTest(unittest.TestCase):
    def test_markdown_tier_is_the_existing_w15_checker(self) -> None:
        ck = CorpusChecker(ROOT)
        res = ck.check()
        self.assertIsNotNone(res.markdown_checker)
        self.assertIsInstance(res.markdown_checker, cdl.Checker)

    def test_w15_private_root_policy_is_reused_unchanged(self) -> None:
        # Mention tier must exclude exactly the w15 tool's private roots.
        self.assertEqual(
            sorted(cdl.PRIVATE_DIRS), [".git", "build", "out", "priv", "reference"]
        )
        self.assertEqual(cdl.PRIVATE_PREFIXES, ("ghidra-proj",))


class ScopingTest(CheckerTestBase):
    def test_only_corpus_docs_are_scanned(self) -> None:
        self.write("docs/own.md", "see [missing](nope.md)\n")  # corpus doc, broken link
        self.write("docs/other.md", "see [missing](also-nope.md)\n")  # not in corpus
        res = self.check({"docs/own.md": "owner"})
        self.assertEqual(res.scanned, ["docs/own.md"])
        self.assertEqual(len(res.markdown_checker.broken), 1)
        self.assertEqual(res.markdown_checker.broken[0].file, "docs/own.md")

    def test_corpus_doc_absence_is_reported_not_scanned(self) -> None:
        res = self.check({"docs/gone.md": "owner"})
        self.assertEqual(res.corpus_missing, ["docs/gone.md"])
        self.assertEqual(res.scanned, [])

    def test_inflight_absence_expected_but_presence_scanned(self) -> None:
        res = self.check({"docs/x.md": "o"}, {"docs/pending.md": "in-flight"})
        self.assertEqual(res.inflight_missing, ["docs/pending.md"])
        self.assertEqual(res.inflight_present, [])
        self.write("docs/pending.md", "arrived\n")
        res2 = self.check({"docs/x.md": "o"}, {"docs/pending.md": "in-flight"})
        self.assertEqual(res2.inflight_present, ["docs/pending.md"])
        self.assertEqual(res2.inflight_missing, [])


class MarkdownTierTest(CheckerTestBase):
    def test_resolving_link_ok_and_missing_link_broken(self) -> None:
        self.write("docs/a.md", "[b](b.md) and [x](missing.md)\n")
        self.write("docs/b.md", "b\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(len(res.markdown_checker.ok), 1)
        self.assertEqual(len(res.markdown_checker.broken), 1)
        self.assertIn("does not exist", res.markdown_checker.broken[0].note)

    def test_private_link_target_is_skipped_not_broken(self) -> None:
        self.write("docs/a.md", "evidence [log](../build/run-1/verify.log) and [img](../priv/x.png)\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(res.markdown_checker.broken, [])
        self.assertEqual(len(res.markdown_checker.skip_private), 2)


class MentionTierTest(CheckerTestBase):
    def test_private_mention_absent_is_not_broken(self) -> None:
        self.write("docs/a.md", "evidence lived in `build/run-xyz/verify.log`\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(res.tracked_misses, {})
        self.assertIn("build/run-xyz/verify.log", res.private_mentions)
        self.assertIn("(absent)", res.private_mentions["build/run-xyz/verify.log"][0])

    def test_private_mention_present_recorded(self) -> None:
        self.write("build/run-1/verify.log", "x\n")
        self.write("docs/a.md", "evidence in `build/run-1/verify.log`\n")
        res = self.check({"docs/a.md": "o"})
        self.assertIn("(present)", res.private_mentions["build/run-1/verify.log"][0])

    def test_tracked_mention_miss_reported(self) -> None:
        self.write("docs/a.md", "source: `tools/gone.py`\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(sorted(res.tracked_misses), ["tools/gone.py"])
        self.assertEqual(res.tracked_misses["tools/gone.py"], ["docs/a.md:1"])

    def test_tracked_mention_hit_ok(self) -> None:
        self.write("tools/here.py", "x\n")
        self.write("docs/a.md", "source: `tools/here.py`\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(res.tracked_misses, {})
        self.assertIn("tools/here.py", res.tracked_ok_mentions)

    def test_placeholders_dirs_and_fenced_mentions_ignored(self) -> None:
        self.write(
            "docs/a.md",
            "`build/<you>/out` `docs/*/x.md` `tools/dir/` `~/home.md`\n"
            "```\n`tools/fenced.py`\n```\n"
            "real `tools/real.py` mention\n",
        )
        self.write("tools/real.py", "x\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(sorted(res.tracked_misses), [])
        self.assertEqual(sorted(res.tracked_ok_mentions), ["tools/real.py"])

    def test_fence_markers_must_match_like_w15_tool(self) -> None:
        text = "~~~\n`tools/tilde.py`\n```\n`tools/nested.py`\n```\nstill fence\n~~~\n`tools/open.py`\n"
        self.write("docs/a.md", text)
        self.write("tools/open.py", "x\n")
        res = self.check({"docs/a.md": "o"})
        # ``` inside a ~~~ fence does not close it; both fenced spans ignored.
        self.assertEqual(sorted(res.tracked_ok_mentions), ["tools/open.py"])

    def test_fragment_stripped_for_existence(self) -> None:
        self.write("docs/a.md", "see `docs/b.md#section`\n")
        self.write("docs/b.md", "# Section\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(res.tracked_misses, {})
        self.assertIn("docs/b.md", res.tracked_ok_mentions)


class BraceExpansionTest(CheckerTestBase):
    def test_shorthand_all_expansions_exist(self) -> None:
        self.write("runtime/src/a.c", "x\n")
        self.write("runtime/src/b.c", "x\n")
        self.write("docs/a.md", "lanes: `runtime/src/{a,b}.c`\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(res.tracked_misses, {})
        self.assertEqual(
            sorted(res.tracked_ok_mentions), ["runtime/src/a.c", "runtime/src/b.c"]
        )

    def test_shorthand_with_missing_expansion_misses_concretely(self) -> None:
        self.write("runtime/src/a.c", "x\n")
        self.write("docs/a.md", "lanes: `runtime/src/{a,b}.c`\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(sorted(res.tracked_misses), ["runtime/src/b.c"])

    def test_unexpandable_pattern_recorded_not_checked(self) -> None:
        self.write("docs/a.md", "weird `tools/{a b}.py` and nested `tools/{a,{b,c}}.py`\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(res.tracked_misses, {})
        self.assertEqual(len(res.pattern_mentions), 2)


class SuggestionTest(CheckerTestBase):
    def test_suggestion_finds_moved_basename(self) -> None:
        self.write("platform/apple/game_identity.json.in", "{}\n")
        self.write("docs/a.md", "proposal `platform/apple/cmake/game_identity.json.in`\n")
        res = self.check({"docs/a.md": "o"})
        misses = sorted(res.tracked_misses)
        self.assertEqual(misses, ["platform/apple/cmake/game_identity.json.in"])
        self.assertEqual(
            suggest_current(self.root, misses[0]), ["platform/apple/game_identity.json.in"]
        )

    def test_suggestion_bounded_and_empty_when_gone(self) -> None:
        self.write("docs/a.md", "`platform/host/drlg_harness.c`\n")
        res = self.check({"docs/a.md": "o"})
        self.assertEqual(
            suggest_current(self.root, sorted(res.tracked_misses)[0]), []
        )


# --------------------------------------------------------------------------
# Real-corpus gate (monotone: fixes pass silently, new breaks fail)
# --------------------------------------------------------------------------


class Wave23_25CorpusGate(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.res = CorpusChecker(ROOT).check()

    def test_all_roster_deliverable_docs_present(self) -> None:
        self.assertEqual(
            self.res.corpus_missing,
            [],
            "wave23-25 roster deliverable docs vanished; owners/root must be notified",
        )

    def test_inflight_state_recorded(self) -> None:
        # Monotone on purpose: a landing in-flight doc must not turn the gate
        # red (it simply starts being scanned); only corpus regressions fail.
        self.assertTrue(set(self.res.inflight_missing) <= set(IN_FLIGHT_DOCS))
        self.assertTrue(set(self.res.inflight_present) <= set(IN_FLIGHT_DOCS))
        self.assertEqual(
            len(self.res.inflight_missing) + len(self.res.inflight_present),
            len(IN_FLIGHT_DOCS),
        )

    def test_no_broken_markdown_links_in_corpus(self) -> None:
        mk = self.res.markdown_checker
        self.assertEqual(
            mk.broken,
            [],
            "broken markdown links appeared in the wave23-25 corpus; see "
            "docs/fleet/DOC_LINKS_W26.md for classification policy and owners",
        )

    def test_markdown_links_never_classify_private_as_ok(self) -> None:
        for l in self.res.markdown_checker.ok:
            parts = PurePosixPath(l.target).parts
            self.assertFalse(
                parts and parts[0] in cdl.PRIVATE_DIRS,
                f"private target slipped into ok bucket: {l.where} ({l.target})",
            )

    def test_tracked_mention_misses_all_acknowledged(self) -> None:
        misses = set(self.res.tracked_misses)
        unknown = sorted(misses - set(ACKNOWLEDGED_MENTION_MISSES))
        self.assertEqual(
            unknown,
            [],
            "new unacknowledged tracked-path mention misses in the wave23-25 "
            "corpus; classify them in ACKNOWLEDGED_MENTION_MISSES (or fix the "
            "doc via its owner) — see docs/fleet/DOC_LINKS_W26.md",
        )

    def test_acknowledged_classification_still_accurate(self) -> None:
        for token, meta in ACKNOWLEDGED_MENTION_MISSES.items():
            self.assertIn(
                meta["sites_doc"],
                CORPUS_DOCS,
                f"acknowledged finding's doc {meta['sites_doc']} left the corpus",
            )

    def test_private_mentions_are_genuinely_private(self) -> None:
        for token in self.res.private_mentions:
            top = token.split("/", 1)[0]
            self.assertTrue(
                top in cdl.PRIVATE_DIRS or top.startswith(cdl.PRIVATE_PREFIXES),
                f"non-private token in private bucket: {token}",
            )

    def test_current_reference_for_proposal_miss_is_accurate(self) -> None:
        hit = suggest_current(ROOT, "platform/apple/cmake/game_identity.json.in")
        self.assertEqual(hit, ["platform/apple/game_identity.json.in"])
        self.assertEqual(suggest_current(ROOT, "platform/host/drlg_harness.c"), [])


def write_snapshot(res: CorpusResult, out_dir: Path) -> tuple[Path, Path]:
    out_dir.mkdir(parents=True, exist_ok=True)
    snap = out_dir / "snapshot.json"
    rep = out_dir / "report.txt"
    snap.write_text(json.dumps(res.as_dict(ROOT), indent=2, sort_keys=True) + "\n", encoding="utf-8")
    d = res.as_dict(ROOT)
    lines = [
        f"w26-doc-links corpus check — {d['utc']} — python {d['python']}",
        f"tool sha256 {d['tool_sha256']}",
        f"test sha256 {d['test_sha256']}",
        f"scanned {len(d['scanned_docs'])} corpus docs; "
        f"corpus_missing={d['corpus_missing']}; inflight_missing={d['inflight_missing']}",
        (
            f"markdown: {d['markdown']['links_total']} links, ok {len(d['markdown']['ok'])}, "
            f"broken {len(d['markdown']['broken'])}, urls {len(d['markdown']['skip_urls'])}, "
            f"private {len(d['markdown']['skip_private'])}, external {len(d['markdown']['skip_external'])}"
        ),
        (
            f"mentions: private {len(d['mentions']['private'])}, tracked-ok "
            f"{len(d['mentions']['tracked_ok'])}, tracked-misses "
            f"{len(d['mentions']['tracked_misses'])}, patterns "
            f"{len(d['mentions']['patterns'])}, ignored {d['mentions']['ignored_count']}"
        ),
    ]
    for token, sites in sorted(d["mentions"]["tracked_misses"].items()):
        lines.append(f"  MISS {token} <- {', '.join(sites)}")
    for token, sites in sorted(d["mentions"]["private"].items()):
        lines.append(f"  priv {token} <- {', '.join(sites)}")
    rep.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return snap, rep


def main_cli(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description="w26-doc-links corpus check (readonly; snapshot only under --out)."
    )
    ap.add_argument("--out", help="unique run dir for snapshot.json/report.txt (e.g. build/w26-doc-links/run-X)")
    args = ap.parse_args(argv)
    res = CorpusChecker(ROOT).check()
    if args.out:
        snap, rep = write_snapshot(res, Path(args.out))
        print(f"wrote {snap}\nwrote {rep}")
    d = res.as_dict(ROOT)
    print("\n".join([
        f"scanned {len(d['scanned_docs'])} corpus docs",
        f"markdown broken: {len(d['markdown']['broken'])}",
        f"tracked mention misses: {sorted(d['mentions']['tracked_misses'])}",
        f"private mentions recorded: {len(d['mentions']['private'])}",
    ]))
    bad = bool(d["corpus_missing"]) or bool(d["markdown"]["broken"]) or bool(
        set(d["mentions"]["tracked_misses"]) - set(ACKNOWLEDGED_MENTION_MISSES)
    )
    return 2 if bad else 0


if __name__ == "__main__":
    if "--out" in sys.argv or "--help" in sys.argv:
        sys.exit(main_cli(sys.argv[1:]))
    unittest.main(verbosity=2)
