#!/usr/bin/env python3
"""Self-test for check_doc_links.py — synthetic trees only, no network.

Builds throwaway directory trees in a tmpdir and checks that the checker
resolves valid repository links, flags broken ones, and *explicitly skips*
URL links, gitignored private evidence paths, and targets that escape the
repository — plus the code-doc (.md mentioned in C/H) rules and the
markdown constructs that must NOT be read as links (fences, code spans,
`array[32][256]` bracket pairs).

Run: python3 tests/test_doc_links.py
"""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(
    (p for p in [HERE, *HERE.parents] if (p / "tools" / "check_doc_links.py").is_file()),
    None,
)
if ROOT is None:  # keep the failure local and obvious
    raise SystemExit("test_doc_links: cannot locate tools/check_doc_links.py above %s" % HERE)
TOOL = ROOT / "tools" / "check_doc_links.py"
sys.path.insert(0, str(TOOL.parent))

import check_doc_links as cdl  # noqa: E402


class DocLinksTestBase(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory(prefix="doc_links_test_")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "repo"
        self.root.mkdir()

    # -- helpers ---------------------------------------------------------

    def write(self, relpath: str, text: str) -> Path:
        p = self.root / relpath
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")
        return p

    def check(self) -> cdl.Checker:
        return cdl.run(self.root, cdl.MAX_FILES_DEFAULT, cdl.MAX_FILE_BYTES_DEFAULT)

    def run_cli(self, *args: str) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, str(TOOL), *args], capture_output=True, text=True
        )

    def targets_of(self, links: list[cdl.Link]) -> set[str]:
        return {l.target for l in links}


class ResolutionTest(DocLinksTestBase):
    def test_valid_relative_link_ok(self) -> None:
        self.write("docs/a.md", "see [b](b.md) and [c](sub/c.md)\n")
        self.write("docs/b.md", "x\n")
        self.write("docs/sub/c.md", "y\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(self.targets_of(ck.ok), {"b.md", "sub/c.md"})

    def test_broken_link_flagged_with_location(self) -> None:
        self.write("docs/a.md", "line1\nsee [missing](nope.md)\n")
        ck = self.check()
        self.assertEqual(len(ck.broken), 1)
        self.assertEqual(ck.broken[0].file, "docs/a.md")
        self.assertEqual(ck.broken[0].line, 2)
        self.assertIn("does not exist", ck.broken[0].note)

    def test_parent_and_root_relative(self) -> None:
        self.write("docs/ARCHITECTURE.md", "x\n")
        self.write("docs/deep/n.md", "[a](../ARCHITECTURE.md) [b](/docs/ARCHITECTURE.md)\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(len(ck.ok), 2)

    def test_urlencoded_and_angle_target(self) -> None:
        self.write("docs/my file.md", "x\n")
        self.write("docs/other file.md", "y\n")
        self.write("docs/a.md", "[p](my%20file.md) [q](<other file.md>)\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])

    def test_image_and_directory_targets(self) -> None:
        self.write("docs/a.md", "![pic](img/p.png) [dir](img)\n")
        self.write("docs/img/p.png", "\x89PNG\r\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(len(ck.ok), 2)

    def test_empty_target_broken(self) -> None:
        self.write("docs/a.md", "[x]()\n")
        ck = self.check()
        self.assertEqual(len(ck.broken), 1)
        self.assertIn("empty", ck.broken[0].note)


class SkipPolicyTest(DocLinksTestBase):
    def test_urls_skipped_explicitly_not_broken(self) -> None:
        self.write(
            "docs/a.md",
            "[h](https://example.com/x) [h2](http://example.com) [m](mailto:a@b.c)\n",
        )
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(len(ck.skip_urls), 3)
        self.assertEqual(ck.url_by_scheme, {"https": 1, "http": 1, "mailto": 1})
        self.assertEqual(ck.links_total, 3)

    def test_private_paths_skipped_explicitly_even_when_absent(self) -> None:
        self.write(
            "docs/a.md",
            "[ev](../build/run-1/evidence.md) [pv](../priv/game/notes.md) "
            "[rf](../reference/upstream/README.md) [out](../out/x.md)\n",
        )
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(len(ck.skip_private), 4)
        self.assertEqual(
            self.targets_of(ck.skip_private),
            {
                "../build/run-1/evidence.md",
                "../priv/game/notes.md",
                "../reference/upstream/README.md",
                "../out/x.md",
            },
        )

    def test_escaping_target_skipped_as_external(self) -> None:
        outside = self.root.parent / "outside.md"
        outside.write_text("x\n", encoding="utf-8")
        self.addCleanup(outside.unlink, missing_ok=True)
        self.write("docs/a.md", "[esc](../../outside.md)\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(len(ck.skip_external), 1)

    def test_home_relative_skipped(self) -> None:
        self.write("docs/a.md", "[h](~/notes.md)\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(len(ck.skip_external), 1)


class AnchorTest(DocLinksTestBase):
    def test_same_file_anchor_ok_and_missing(self) -> None:
        self.write("docs/a.md", "# Head\n[ok](#head) [bad](#nope)\n")
        ck = self.check()
        self.assertEqual(len(ck.ok), 1)
        self.assertEqual(len(ck.broken), 1)
        self.assertIn("missing anchor", ck.broken[0].note)

    def test_anchor_in_target_uses_github_slug(self) -> None:
        # Em dash is dropped (not replaced), so ': ' -> '-', ' — ' -> '--'.
        self.write(
            "docs/DIFFTEST.md",
            "## DT-013 — SHR rewrites a defined overflow flag (corrected)\nbody\n",
        )
        self.write("docs/a.md", "[d](DIFFTEST.md#dt-013--shr-rewrites-a-defined-overflow-flag-corrected) [x](DIFFTEST.md#no-such)\n")
        ck = self.check()
        self.assertEqual(len(ck.ok), 1)
        self.assertEqual(len(ck.broken), 1)
        self.assertIn("missing anchor in target", ck.broken[0].note)

    def test_duplicate_headings_get_numeric_suffix(self) -> None:
        self.write("docs/a.md", "## Same\n## Same\n[a](#same) [b](#same-1) [c](#same-2)\n")
        ck = self.check()
        self.assertEqual(len(ck.ok), 2)
        self.assertEqual(len(ck.broken), 1)
        self.assertEqual(ck.broken[0].target, "#same-2")

    def test_fragments_only_verified_for_md_targets(self) -> None:
        self.write("docs/a.md", "[s](b.txt#whatever)\n")
        self.write("docs/b.txt", "plain\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])


class MarkdownConstructsTest(DocLinksTestBase):
    def test_fenced_block_not_scanned(self) -> None:
        self.write("docs/a.md", "```\n[fake](missing.md)\n```\n[real](b.md)\n")
        self.write("docs/b.md", "x\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(ck.links_total, 1)
        self.assertEqual(self.targets_of(ck.ok), {"b.md"})

    def test_inline_code_span_not_scanned(self) -> None:
        # Real-world case: docs/research/prior-art/render-wrappers.md line 36
        self.write("docs/a.md", "`[[0x7C11D4]+0](bits, w, h)` = FillYBufferTable\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(ck.links_total, 0)

    def test_array_bracket_pairs_not_links(self) -> None:
        self.write("docs/a.md", "shadows[32][256] and light[16][256] and [13][3]\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(ck.links_total, 0)

    def test_reference_style_resolved_and_undefined_flagged(self) -> None:
        self.write(
            "docs/a.md",
            "[id]: b.md \"title\"\n"
            "[collapsed]: b.md\n"
            "see [full][id], [collapsed][], and [broken][undef]\n",
        )
        self.write("docs/b.md", "x\n")
        ck = self.check()
        self.assertEqual(self.targets_of(ck.ok), {"b.md"})
        self.assertEqual(len(ck.ok), 4)  # 2 definitions + full + collapsed usage
        self.assertEqual(len(ck.broken), 1)
        self.assertEqual(ck.broken[0].target, "[broken]")
        self.assertIn("undefined reference id", ck.broken[0].note)

    def test_multibyte_and_broken_files_tolerated(self) -> None:
        self.write("docs/a.md", "ünïcødé — ok\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])


class CodeDocTest(DocLinksTestBase):
    def test_dangling_md_mention_flagged(self) -> None:
        self.write("src/mod.c", "/* see MISSING_DOC.md for details */\n")
        ck = self.check()
        self.assertEqual(len(ck.broken), 1)
        self.assertEqual(ck.broken[0].kind, "code-doc")
        self.assertEqual(ck.broken[0].target, "MISSING_DOC.md")
        self.assertEqual(ck.broken[0].line, 1)

    def test_existing_doc_mention_ok(self) -> None:
        self.write("docs/REAL.md", "x\n")
        self.write("src/mod.c", "/* see docs/REAL.md */\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(len(ck.ok), 1)

    def test_mention_of_existing_basename_ok(self) -> None:
        self.write("docs/deep/README.d2r.md", "x\n")
        self.write("src/mod.c", "/* see README.d2r.md */\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])

    def test_private_mention_skipped_explicitly(self) -> None:
        self.write("src/mod.c", "/* evidence: build/run-7/trace.md */\n")
        ck = self.check()
        self.assertEqual(ck.broken, [])
        self.assertEqual(len(ck.skip_private), 1)


class CliTest(DocLinksTestBase):
    def test_exit_0_clean_exit_2_broken(self) -> None:
        self.write("docs/a.md", "[ok](b.md)\n")
        self.write("docs/b.md", "x\n")
        clean = self.run_cli("--root", str(self.root))
        self.assertEqual(clean.returncode, 0, clean.stdout + clean.stderr)
        self.assertIn("clean", clean.stdout)
        self.assertIn("skipped URLs (no network, by policy): 0", clean.stdout)

        self.write("docs/c.md", "[bad](ghost.md)\n")
        broken = self.run_cli("--root", str(self.root))
        self.assertEqual(broken.returncode, 2, broken.stdout + broken.stderr)
        self.assertIn("docs/c.md", broken.stdout)
        self.assertIn("ghost.md", broken.stdout)

    def test_exit_1_bad_root(self) -> None:
        proc = self.run_cli("--root", str(self.root / "does-not-exist"))
        self.assertEqual(proc.returncode, 1)
        self.assertIn("not a directory", proc.stderr)

    def test_deterministic_output(self) -> None:
        self.write("docs/a.md", "[b](b.md) [u](https://x.example) [bad](g.md)\n")
        self.write("docs/b.md", "x\n")
        one = self.run_cli("--root", str(self.root)).stdout
        two = self.run_cli("--root", str(self.root)).stdout
        self.assertEqual(one, two)
        self.assertIn("broken: 1", one)

    def test_max_file_bytes_skips_large_files(self) -> None:
        self.write("docs/big.md", "[bad](ghost.md)\n" + "x" * 200)
        proc = self.run_cli("--root", str(self.root), "--max-file-bytes", "64")
        self.assertEqual(proc.returncode, 0, proc.stdout)
        self.assertIn("clean", proc.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
