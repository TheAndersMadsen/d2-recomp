"""Census contract tests for the enlarged d2r_cine_bink_metadata callers.

Proves the checker (tools/check_cine_metadata_callers.py) actually gates:
clean on this tree, and fails on synthesized drift — shrunken header, partial
positional initializer, unregistered consumer, vendor-facts pollution — plus
a real gcc/clang layout probe of the 20-byte struct (skipped, explicitly,
when no compiler exists).
Run: python3 tests/astra_wave32/test_cine_metadata_callers.py
"""
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools"))

import check_cine_metadata_callers as checker  # noqa: E402

HEADER_REL = Path("platform/host/cine.h")

GOOD_HEADER = """\
#ifndef D2R_HOST_CINE_H
#define D2R_HOST_CINE_H
#include <stdint.h>
enum {
    D2R_CINE_BINK_EXACT_TOTAL_FRAMES = 1u,
    D2R_CINE_BINK_HEADER_MODE_VERIFIED = 2u,
    D2R_CINE_BINK_EXACT_RATE = 4u
};
typedef struct d2r_cine_bink_metadata {
    uint32_t valid;
    uint32_t total_frames;
    uint32_t header_dimension_mode;
    uint32_t rate_num, rate_den; /* raw frames/second rational */
} d2r_cine_bink_metadata;
typedef struct d2r_cine d2r_cine;
int d2r_cine_get_bink_metadata(const d2r_cine *c,
                              d2r_cine_bink_metadata *out);
#endif
"""

SHRUNKEN_HEADER = GOOD_HEADER.replace(
    "    uint32_t rate_num, rate_den; /* raw frames/second rational */\n", "")


class FakeRoot:
    """Minimal synthetic repo: header + one registered consumer each way."""

    def __init__(self, header_text, consumer_text=""):
        self.dir = Path(tempfile.mkdtemp(prefix="d2r-cine-callers-"))
        (self.dir / "platform/host").mkdir(parents=True)
        (self.dir / "metadata/abi").mkdir(parents=True)
        (self.dir / HEADER_REL).write_text(header_text, encoding="utf-8")
        self.consumer = self.dir / "platform/host/consumer.c"
        if consumer_text:
            self.consumer.write_text(consumer_text, encoding="utf-8")

    def cleanup(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def census(self):
        """Census recognizing exactly the synthetic tree's own files."""
        items = {HEADER_REL.as_posix(): ("definition", True)}
        if self.consumer.exists():
            items["platform/host/consumer.c"] = ("consumer", True)
        return items


def check_with(root, census):
    saved = checker.CENSUS
    checker.CENSUS = census
    try:
        return checker.check(root.dir)
    finally:
        checker.CENSUS = saved


def errors(findings):
    return [(f[1], f[3]) for f in findings if f[0] == "error"]


class CleanSyntheticTree(unittest.TestCase):
    def test_designated_consumer_passes(self):
        root = FakeRoot(GOOD_HEADER,
                        '#include "cine.h"\n'
                        "d2r_cine_bink_metadata reset(void) {\n"
                        "    return (d2r_cine_bink_metadata)"
                        "{.header_dimension_mode = UINT32_MAX};\n"
                        "}\n")
        try:
            self.assertEqual(errors(check_with(root, root.census())), [])
        finally:
            root.cleanup()


class DriftIsCaught(unittest.TestCase):
    def test_shrunken_header_fails(self):
        root = FakeRoot(SHRUNKEN_HEADER, '#include "cine.h"\n'
                        "d2r_cine_bink_metadata m;\n")
        try:
            msgs = " | ".join(m for _, m in errors(check_with(root,
                                                              {})))
            self.assertIn("field model drift", msgs)
        finally:
            root.cleanup()

    def test_partial_positional_initializer_fails(self):
        root = FakeRoot(GOOD_HEADER,
                        '#include "cine.h"\n'
                        "d2r_cine_bink_metadata stale(void) {\n"
                        "    /* 3 of 5 fields: how appended fields rot. */\n"
                        "    return (d2r_cine_bink_metadata)"
                        "{0, 0, UINT32_MAX};\n"
                        "}\n")
        try:
            msgs = " | ".join(m for _, m in
                              errors(check_with(root, root.census())))
            self.assertIn("partial positional initializer", msgs)
        finally:
            root.cleanup()

    def test_unregistered_consumer_fails(self):
        root = FakeRoot(GOOD_HEADER,
                        '#include "cine.h"\n'
                        "d2r_cine_bink_metadata m;\n")
        try:
            findings = check_with(root, {})  # census unaware of consumer
            msgs = " | ".join(m for _, m in errors(findings))
            self.assertIn("unregistered", msgs)
        finally:
            root.cleanup()

    def test_stale_size_assert_fails(self):
        root = FakeRoot(GOOD_HEADER,
                        '#include "cine.h"\n'
                        '#include <stddef.h>\n'
                        "_Static_assert(sizeof(d2r_cine_bink_metadata)"
                        " == 12, old);\n")
        try:
            msgs = " | ".join(m for _, m in
                              errors(check_with(root, root.census())))
            self.assertIn("stale size assertion", msgs)
        finally:
            root.cleanup()

    def test_hardcoded_memset_fails(self):
        root = FakeRoot(GOOD_HEADER,
                        '#include "cine.h"\n'
                        "#include <string.h>\n"
                        "struct holder { d2r_cine_bink_metadata"
                        " bink_metadata; };\n"
                        "void wipe(struct holder *h) {\n"
                        "    memset(&h->bink_metadata, 0xa5, 12);\n"
                        "}\n")
        try:
            msgs = " | ".join(m for _, m in
                              errors(check_with(root, root.census())))
            self.assertIn("hardcodes 12 bytes", msgs)
        finally:
            root.cleanup()

    def test_native_symbol_in_vendor_json_fails(self):
        root = FakeRoot(GOOD_HEADER)
        try:
            (root.dir / "metadata/abi/cine_fake_verified.json").write_text(
                '{"struct": "d2r_cine_bink_metadata"}', encoding="utf-8")
            msgs = " | ".join(m for _, m in errors(check_with(root, {})))
            self.assertIn("vendor ABI", msgs)
        finally:
            root.cleanup()

    def test_stale_census_entry_fails(self):
        root = FakeRoot(GOOD_HEADER)  # no consumer file at all
        try:
            census = {"platform/host/consumer.c": ("consumer", True)}
            msgs = " | ".join(m for _, m in errors(check_with(root, census)))
            self.assertIn("stale census entry", msgs)
        finally:
            root.cleanup()


class RealTree(unittest.TestCase):
    def test_repo_is_clean(self):
        findings = checker.check(REPO)
        errs = errors(findings)
        self.assertEqual(errs, [], "real tree drifted: %r" % (errs,))

    def test_census_matches_reality(self):
        findings = checker.check(REPO)
        roles = {f[1]: f[3].split("]")[0].split("[", 1)[1]
                 for f in findings if f[3].startswith("census[")}
        for rel, (role, _) in checker.CENSUS.items():
            self.assertEqual(roles.get(rel), role,
                             "census role mismatch for %s" % rel)


@unittest.skipUnless(shutil.which("gcc") or shutil.which("clang"),
                     "no C compiler installed")
class CompileProbe(unittest.TestCase):
    def test_real_layout_is_20_bytes(self):
        findings = []
        result = checker.compile_probe(REPO, findings)
        errs = errors(findings)
        self.assertEqual(errs, [], "probe drifted: %r" % (errs,))
        self.assertTrue(result and result["results"],
                        "no compiler lane ran")
        for cc, got in result["results"].items():
            self.assertEqual(got["sizeof"], 20, cc)
            self.assertEqual(got["alignof"], 4, cc)
            self.assertEqual(got["offsets"], [0, 4, 8, 12, 16], cc)


if __name__ == "__main__":
    unittest.main(verbosity=2)
