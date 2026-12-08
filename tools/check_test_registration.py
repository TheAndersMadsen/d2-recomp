#!/usr/bin/env python3
"""check_test_registration.py — read-only audit of focused tests vs build targets.

Answers one question per candidate test file: is it reachable from the
existing build/CI registration, or is it manual-only? Read-only by design:
this tool never edits, builds, or executes anything it audits.

Audited registration sources (bounded, textual):
  * Makefile and platform/host/host.mk (host.mk is `include`d by the Makefile)
  * .github/workflows/ci.yml (make / check_all.sh invocations)

Classification per candidate:
  AUTO_WILDCARD  matches a `$(wildcard ...)` pattern in the audited make files
                 (the generic runtime rule auto-builds runtime/src/*_test.c);
                 attributed to targets whose rules use the wildcard directly
                 or a variable derived from it (e.g. RUNTIME_MODULE_TARGETS).
  REGISTERED     the exact repo-relative path appears in an audited make rule
                 (recipe or prerequisite line, including artifact rules such
                 as `$(BUILD_DIR)/x_test:` reached from a phony target), or
                 the file is named as a Python module (`-m unittest
                 tests.x_y` registers tests/x_y.py), or it sits under a
                 `unittest discover -s DIR` root. Attribution walks the
                 prerequisite/sub-make graph backwards to the runnable phony
                 targets.
  MANUAL_ONLY    known candidate with zero registration references; a runnable
                 command is echoed *only* from the curated table below, each
                 entry carrying owner-published provenance plus an `evidence`
                 kind: `direct` (standalone suite exercising the file itself)
                 or `runner-mediated` (the command replays an owner-published
                 driver/snapshot script, so it proves the owner's frozen run,
                 not a registered lane of the live tree). The tool never
                 invents a command and never claims unregistered tests are
                 runnable on its own.
  UNREGISTERED   no registration references and not in the curated table
                 (possible via --scan or --candidate); needs human triage.
  MISSING        candidate path does not exist in the working tree.

Coverage flags per candidate (informational only; CI wiring belongs to the
build owner and never changes the classification):
  ci_covered     True when a registering target is reachable from a make or
                 check_all.sh invocation in ci.yml (through sub-make closure).

Honest limits (do not oversell): detection is textual over exactly the audited
files. Dynamically generated rules, `eval`, wildcards over patterns not present
in those files, registration living outside them, and tests reachable only by
hand are invisible to this tool. The default candidate set is the curated
table below — a bounded, hand-picked audit scope, never a tree-wide census
(use --scan for a heuristic triage aid); an empty gap result means "no gap in
the audited files among the candidates", never "every test in the repository
is registered". A curated entry whose file turns out to be registered simply
classifies REGISTERED; its fallback command is printed only while the file is
MANUAL_ONLY, so landing a registration always supersedes the curated entry.

Exit codes: 0 = every candidate registered/auto, 2 = at least one gap
(MANUAL_ONLY / UNREGISTERED / MISSING), 1 = operational error. Stdlib only.
"""

from __future__ import annotations

import argparse
import fnmatch
import json
import re
import sys
from pathlib import Path

MAKE_FILES = ("Makefile", "platform/host/host.mk")
CI_FILE = ".github/workflows/ci.yml"

# Curated known focused tests with owner-published run commands. This table is
# the tool's default audit scope; every entry must carry provenance, a command
# quoted verbatim from the owner's published evidence (never synthesized from
# the file name) and an evidence kind: "direct" exercises the file itself,
# "runner-mediated" replays an owner-published driver/snapshot script (proof
# of the owner's frozen run, not of a registered lane). A command naming a
# path under gitignored build/ is only usable while that private snapshot
# exists; the entry's provenance doc is the durable reference.
KNOWN_MANUAL_TESTS = {
    "tests/astra_wave15/memory_access_test.c": {
        "kind": "c",
        "delivered_by": "w15-memory (wave15 DONE); aggregate registration landed by build owner",
        "provenance": "docs/fleet/status/w15-memory.md READY TO COMMIT; request in docs/fleet/outbox/w15-memory.md (TO w15-build / root)",
        "command": (
            "mkdir -p build/w16-test-registration && "
            "O=$(mktemp -d build/w16-test-registration/regcheck-XXXXXX) && "
            "nice -n 10 gcc -std=c11 -O1 -D_DEFAULT_SOURCE=1 -Wall -Wextra -Werror "
            "-Iruntime/include runtime/src/address_space.c "
            "tests/astra_wave15/memory_access_test.c -o \"$O/memory_access_test\" "
            "&& \"$O/memory_access_test\""
        ),
        "command_note": (
            "gcc shown (one-compiler audit budget); owner published matching "
            "Clang frozen evidence in status/w15-memory.md"
        ),
        "evidence": "direct",
    },
    "tests/astra_wave15/save_header_test.py": {
        "kind": "python",
        "delivered_by": "w15-save-fixture (wave15; status file absent)",
        "provenance": "tests/astra_wave15/save_header_test.py docstring; wave15 roster w15-save-fixture",
        "command": "python3 tests/astra_wave15/save_header_test.py",
        "command_note": "writes per-run summaries under gitignored build/w15-save-fixture/",
        "evidence": "direct",
    },
    "tests/test_doc_links.py": {
        "kind": "python",
        "delivered_by": "w15-doclinks (wave15; status file absent)",
        "provenance": "tests/test_doc_links.py docstring; companion tools/check_doc_links.py",
        "command": "python3 tests/test_doc_links.py",
        "command_note": "synthetic tmpdir trees only; no network",
        "evidence": "direct",
    },
    "tests/test_third_party.py": {
        "kind": "python",
        "delivered_by": "w15-license-check (wave15); aggregate registration landed by build owner",
        "provenance": "tests/test_third_party.py docstring; companion tools/check_third_party.py",
        "command": "python3 tests/test_third_party.py",
        "command_note": "also runs as `make test` member `-m unittest tests.test_third_party`",
        "evidence": "direct",
    },
    "tests/test_mapview.py": {
        "kind": "python",
        "delivered_by": "w15-mapview (wave15; status file absent)",
        "provenance": "tests/test_mapview.py docstring; companion tools/mapview.py",
        "command": "python3 tests/test_mapview.py",
        "command_note": "outputs to unique per-run dirs under gitignored build/w15-mapview/",
        "evidence": "direct",
    },
    "tests/drlg_harness_test.py": {
        "kind": "python",
        "delivered_by": "w13-drlg; verified unchanged by w15-map-trace",
        "provenance": "docs/fleet/status/w13-drlg.md and docs/fleet/status/w15-map-trace.md VERIFY sections",
        "command": "PYTHONDONTWRITEBYTECODE=1 python3 tests/drlg_harness_test.py",
        "command_note": "synthetic capture/compositing regressions; no game files",
        "evidence": "direct",
    },
    # --- wave 24 audit extension: published wave-19/20/22/23 fixtures -------
    "tests/astra_wave19/async_preflight_test.c": {
        "kind": "c",
        "delivered_by": (
            "w19-async-preflight; Makefile lanes test-async-preflight{,-sanitize} "
            "landed by the build owner (w19 request inherited by w21-aggregate)"
        ),
        "provenance": (
            "docs/fleet/status/w19-async-preflight.md VERIFY; registration "
            "request docs/fleet/outbox/w19-async-preflight.md (TO root / w18-build)"
        ),
        "command": (
            "python3 build/w19-async-preflight/verify.py negative && "
            "python3 build/w19-async-preflight/verify.py positive"
        ),
        "command_note": (
            "gitignored owner snapshot verifier (replays frozen wave-19 inputs); "
            "prefer the registered lanes `make test-async-preflight{,-sanitize}`"
        ),
        "evidence": "runner-mediated",
    },
    "tests/astra_wave20/seh_activation_test.c": {
        "kind": "c",
        "delivered_by": (
            "w20-seh-activation; Makefile lanes test-seh-activation{,-sanitize} "
            "landed by the build owner (w20 request inherited by w21-aggregate)"
        ),
        "provenance": (
            "docs/fleet/status/w20-seh-activation.md VERIFY; registration "
            "request docs/fleet/outbox/w20-seh-activation.md (TO w18-build / root); "
            "portable rerun docs/reversing/SEH_ACTIVATION.md"
        ),
        "command": "nice -n 10 python3 build/w20-seh-activation/verify.py",
        "command_note": (
            "gitignored owner snapshot verifier (`--live` republished inputs); "
            "prefer the registered lanes `make test-seh-activation{,-sanitize}`"
        ),
        "evidence": "runner-mediated",
    },
    "tests/astra_wave22/async_source_test.c": {
        "kind": "c",
        "delivered_by": "w22-async-source (wave22; outbox at repo-root outbox/)",
        "provenance": (
            "docs/fleet/status/w22-async-source.md VERIFY; registration request "
            "outbox/w22-async-source.md (TO root / w21-aggregate)"
        ),
        "command": "python3 build/w22-async-source/verify.py",
        "command_note": (
            "UNREGISTERED: gitignored owner snapshot verifier replaying the "
            "frozen wave-22 inputs (gcc+clang lanes sequential); it proves the "
            "owner's run, not a registered lane — registration still outstanding"
        ),
        "evidence": "runner-mediated",
    },
    "tests/astra_wave22/seh_recovery_test.c": {
        "kind": "c",
        "delivered_by": "w22-seh-recovery (wave22; outbox at repo-root outbox/)",
        "provenance": (
            "docs/fleet/status/w22-seh-recovery.md VERIFY; portable rerun "
            "docs/reversing/SEH_RECOVERY.md; registration request "
            "outbox/w22-seh-recovery.md (TO w21-aggregate / root)"
        ),
        "command": "nice -n 10 python3 build/w22-seh-recovery/verify.py",
        "command_note": (
            "UNREGISTERED: gitignored owner snapshot verifier (`--live` for "
            "republished inputs); portable two-compiler recipe in "
            "SEH_RECOVERY.md — registration still outstanding"
        ),
        "evidence": "runner-mediated",
    },
    "tests/astra_wave20/save_itemdb_verify.py": {
        "kind": "python",
        "delivered_by": "w20-save-integration-check",
        "provenance": (
            "docs/fleet/status/w20-save-integration-check.md and "
            "docs/fleet/SAVE_ITEMDB_VERIFICATION.md"
        ),
        "command": "python3 tests/astra_wave20/save_itemdb_verify.py",
        "command_note": (
            "gcc lane; owner also published `--cc clang` as a separate "
            "single-compiler run. Runner-mediated integration driver: freezes "
            "the six d2s/d2s_itemdb sources+headers and compiles them itself "
            "(unit/integration/sanitize/baseline); only the unit module is "
            "auto-registered via runtime/src/d2s_itemdb_test.c — the "
            "integration lane is registered nowhere"
        ),
        "evidence": "runner-mediated",
    },
    "tests/test_d2s_bundle.py": {
        "kind": "python",
        "delivered_by": "w23-bundle-guard",
        "provenance": "docs/fleet/status/w23-bundle-guard.md VERIFY section",
        "command": "nice -n 10 python3 tests/test_d2s_bundle.py",
        "command_note": (
            "direct unittest suite on authored fixtures; the real-bundle cases "
            "skip when the private tree is inaccessible; owner classification: "
            "standalone, needs no make target"
        ),
        "evidence": "direct",
    },
    # --- wave 37 census extension: stable authored standalone regressions ----
    # Four owner-documented suites with an expected manual status (no make
    # lane anywhere in the audited files). Curating them reports the actual
    # registration gap honestly instead of leaving them UNREGISTERED triage
    # bait; a future lane from the build owner supersedes each entry exactly
    # like any curated fallback (withheld while REGISTERED).
    "tests/astra_wave21/public_header_verify.py": {
        "kind": "python",
        "delivered_by": (
            "w36-headers-cine (active owner; successor of w31-headers-next, "
            "originally w21-header-check with w25 fail-closed semantics)"
        ),
        "provenance": (
            "docs/fleet/PUBLIC_HEADER_VERIFICATION.md; "
            "docs/fleet/status/w31-headers-next.md VERIFY"
        ),
        "command": "python3 tests/astra_wave21/public_header_verify.py",
        "command_note": (
            "direct: dual-compiler standalone compile/link probes of the "
            "published public headers (contract-stated C++ callers linked "
            "and executed); unique per-run dirs under gitignored "
            "build/w31-headers-next/; required modules fail closed"
        ),
        "evidence": "direct",
    },
    "tests/astra_wave32/test_cine_metadata_callers.py": {
        "kind": "python",
        "delivered_by": "w32-cine-callers",
        "provenance": (
            "docs/fleet/status/w32-cine-callers.md VERIFY; "
            "docs/fleet/CINE_METADATA_CALLERS.md"
        ),
        "command": "nice -n 10 python3 tests/astra_wave32/test_cine_metadata_callers.py",
        "command_note": (
            "direct: 11 unittest cases gating the companion census checker "
            "tools/check_cine_metadata_callers.py (synthetic drift negatives "
            "plus real-tree census agreement); probe dirs under gitignored "
            "build/w32-cine-callers/"
        ),
        "evidence": "direct",
    },
    "tests/astra_wave33/apple_geometry_order_test.py": {
        "kind": "python",
        "delivered_by": "w33-apple-geometry",
        "provenance": (
            "docs/fleet/status/w33-apple-geometry.md VERIFY; "
            "docs/fleet/APPLE_GEOMETRY_ORDER.md"
        ),
        "command": "python3 tests/astra_wave33/apple_geometry_order_test.py",
        "command_note": (
            "direct: source-order and caller-queue geometry regression; "
            "builds its SDL-input harness with gcc and clang into frozen "
            "verify dirs under gitignored build/w33-apple-geometry/"
        ),
        "evidence": "direct",
    },
    "tests/astra_wave35/thread_membership_test.c": {
        "kind": "c",
        "delivered_by": "w35-thread-membership",
        "provenance": (
            "docs/fleet/status/w35-thread-membership.md VERIFY; "
            "docs/fleet/THREAD_MEMBERSHIP.md; the wave-36 frame-lane Makefile "
            "header keeps this work out of every link set by owner decision"
        ),
        "command": "bash build/w35-thread-membership/final-tuhnxd9_/verify.sh",
        "command_note": (
            "runner-mediated: gitignored frozen-snapshot replay (gcc, clang "
            "and clang-ASan/UBSan lanes over the owner-frozen 51 inputs); it "
            "proves the owner's published run, not a live lane — prefer a "
            "future registered lane; the wave-37 runtime-thread-adoption "
            "owner is integrating this API"
        ),
        "evidence": "runner-mediated",
    },
    # --- wave 42 census extension: completed wave-38 tests registered by ----
    # the wave-40 build owner. Both files classify REGISTERED via their landed
    # make lanes today, so their curated fallback commands are withheld;
    # curating them (one entry each, served from the w40-focused-registration
    # census handoff docs/fleet/outbox/w40-focused-registration.md TO root)
    # documents owner provenance and means a future lane loss degrades to an
    # honest MANUAL_ONLY gap with a published command, not UNREGISTERED
    # triage bait. In-flight wave-42 registrations are deliberately NOT
    # curated here (their owners have not finished; no planned build is
    # claimed registered).
    "tests/astra_wave38/test_cooperative_exit.py": {
        "kind": "python",
        "delivered_by": (
            "w38-exit-propagation (gate suite); aggregate-only make lane "
            "test-cooperative-exit landed by w40-focused-registration; "
            "ci.yml synthetic-job wiring by w41-exit-ci"
        ),
        "provenance": (
            "docs/fleet/status/w40-focused-registration.md VERIFY; CI wiring "
            "docs/fleet/status/w41-exit-ci.md; census handoff "
            "docs/fleet/outbox/w40-focused-registration.md (TO root)"
        ),
        "command": "nice -n 10 python3 tests/astra_wave38/test_cooperative_exit.py",
        "command_note": (
            "direct: the gate freezes its own core closure and internally "
            "compiles+runs its probe plus both legacy lanes under gcc AND "
            "clang (~6s) into unique per-run dirs under gitignored "
            "build/w38-exit-propagation/; it is registered aggregate-only "
            "and single-passed by tools/check_all.sh, so it must never run "
            "once per CC pass"
        ),
        "evidence": "direct",
    },
    "tests/astra_wave38/cine_surface_owner_test.c": {
        "kind": "c",
        "delivered_by": (
            "w38-surface-lease (suite); make lanes "
            "test-cine-surface-owner{,-sanitize} landed by "
            "w40-focused-registration"
        ),
        "provenance": (
            "docs/fleet/status/w40-focused-registration.md VERIFY (exact "
            "closure, frozen proof build/w40-focused-registration/frozen-*); "
            "census handoff docs/fleet/outbox/w40-focused-registration.md "
            "(TO root)"
        ),
        "command": (
            "O=$(mktemp -d build/w42-census-update/regcheck-XXXXXX) && "
            "nice -n 10 gcc -std=c11 -O1 -g -Wall -Wextra -Werror "
            "-Iruntime/include -Iplatform/host "
            "tests/astra_wave38/cine_surface_owner_test.c "
            "platform/host/cine_surface_owner.c "
            "platform/host/cine_frame_copy.c "
            "runtime/src/address_space.c -o \"$O/cine_surface_owner_test\" "
            "-pthread -Wl,--wrap=d2r_mem_unmap && "
            "timeout 30 \"$O/cine_surface_owner_test\""
        ),
        "command_note": (
            "direct: gcc shown (one-compiler audit budget; owner also "
            "published sanitizer-twin and clang evidence). The registered "
            "lanes are the primary path — this fallback replays the exact "
            "w40-published closure (authored test + cine_surface_owner + "
            "cine_frame_copy + address_space, single GNU ld wrap "
            "--wrap=d2r_mem_unmap, timeout 30 per executable) in a unique "
            "per-run dir"
        ),
        "evidence": "direct",
    },
}

TARGET_NAME_RE = r"[A-Za-z0-9][\w.-]*"
RULE_HEADER_RE = re.compile(r"^([^#\t][^=]*?):(?!=)\s*(.*)$")
ASSIGN_RE = re.compile(r"^([A-Za-z_]\w*)\s*[:?+]?=\s*(.*)$")
WILDCARD_RE = re.compile(r"\$\(wildcard\s+([^)]+)\)")
VAR_RE = re.compile(r"\$\((\w+)\)")
SUBMAKE_RE = re.compile(r"\$\(MAKE\)\s+(.*)")
DISCOVER_RE = re.compile(r"unittest\s+discover\s+-s\s+(\S+)")
ARTIFACT_RE = re.compile(r"^\$\{?[\w()]+\}/?([\w.-]+)$")


class Rule:
    __slots__ = ("names", "plain", "artifacts", "text", "source", "line")

    def __init__(self, names, source, line):
        self.names = names                      # raw names before ':'
        self.plain = [n for n in names if re.fullmatch(TARGET_NAME_RE, n)]
        self.artifacts = []
        for n in names:
            if n not in self.plain:
                flat = ARTIFACT_RE.match(n)
                self.artifacts.append(flat[1] if flat else n)
        self.text = ""                          # prereqs + joined recipes
        self.source = source
        self.line = line


class Registration:
    def __init__(self):
        self.sources = {}        # audited file -> text
        self.rules = []          # Rule list, in file order
        self.targets = set()     # plain target names
        self.edges = {}          # plain target -> referenced names
        self.wildcards = []      # literal wildcard patterns
        self.wildcard_targets = set()
        self.discover = {}       # discover dir -> set(plain target names)
        self.variables = {}      # simply assigned make variables
        self.ci_direct = set()   # test paths invoked directly by ci.yml
        self.unresolved_vars = set()


def join_continuations(lines):
    joined, buffer = [], ""
    for line in lines:
        if buffer:
            line = buffer + " " + line.strip()
        if line.rstrip().endswith("\\"):
            buffer = line.rstrip()[:-1]
            continue
        buffer = ""
        joined.append(line)
    if buffer:
        joined.append(buffer)
    return joined


def parse_registration(root):
    reg = Registration()
    for name in MAKE_FILES:
        path = root / name
        if not path.is_file():
            raise SystemExit("operational error: missing registration file %s" % name)
        reg.sources[name] = path.read_text(errors="replace")
    ci_path = root / CI_FILE
    reg.sources[CI_FILE] = ci_path.read_text(errors="replace") if ci_path.is_file() else ""

    variables = {}            # simply (one-line) assigned variables
    wildcard_vars = set()     # variables assigned from a $(wildcard ...)
    derived_vars = set()      # variables referencing wildcard variables

    def track_assignment(name, value):
        variables[name] = value
        reg.variables[name] = value
        if "$(wildcard" in value:
            wildcard_vars.add(name)
            for pattern in WILDCARD_RE.findall(value):
                reg.wildcards.extend(pattern.split())
        elif any("$(%s)" % v in value for v in wildcard_vars | derived_vars):
            derived_vars.add(name)

    for source, text in reg.sources.items():
        if source == CI_FILE:
            continue
        current = None         # Rule under construction
        for lineno, line in enumerate(join_continuations(text.splitlines()), 1):
            if line.startswith("\t"):
                if current is None:
                    continue
                body = line.lstrip("\t")
                current.text += "\n" + body
                for pattern in WILDCARD_RE.findall(body):
                    reg.wildcards.extend(pattern.split())
                    reg.wildcard_targets.update(current.plain)
                if any("$(%s)" % v in body for v in wildcard_vars | derived_vars):
                    reg.wildcard_targets.update(current.plain)
                submake = SUBMAKE_RE.search(body)
                if submake:
                    for target in current.plain:
                        deps = reg.edges.setdefault(target, set())
                        for word in submake[1].split():
                            if word.startswith("-") or "=" in word:
                                continue
                            var = VAR_RE.fullmatch(word)
                            if var:
                                if var[1] in variables:
                                    deps.update(
                                        w for w in variables[var[1]].split()
                                        if re.fullmatch(TARGET_NAME_RE, w))
                                else:
                                    reg.unresolved_vars.add(var[1])
                                continue
                            if re.fullmatch(TARGET_NAME_RE, word):
                                deps.add(word)
                found = DISCOVER_RE.search(body)
                if found:
                    reg.discover.setdefault(found[1].strip("'\""), set()).update(current.plain)
                continue
            header = RULE_HEADER_RE.match(line)
            if header:
                names = header[1].split()
                current = Rule(names, source, lineno)
                current.text += header[2]
                reg.rules.append(current)
                reg.targets.update(current.plain)
                for target in current.plain:
                    deps = reg.edges.setdefault(target, set())
                    for word in header[2].split():
                        var = VAR_RE.fullmatch(word)
                        if var and var[1] in variables:
                            for w in variables[var[1]].split():
                                if re.fullmatch(TARGET_NAME_RE, w):
                                    deps.add(w)
                        flat = ARTIFACT_RE.match(word)
                        deps.add(flat[1] if flat else word)
                continue
            current = None
            assign = ASSIGN_RE.match(line)
            if assign:
                track_assignment(assign[1], assign[2])
    return reg


def reverse_reachable(reg, seeds):
    """All names that can reach any of `seeds` through the prerequisite graph."""
    reverse = {}
    for source_name, deps in reg.edges.items():
        for dep in deps:
            reverse.setdefault(dep, set()).add(source_name)
    seen, stack = set(), list(seeds)
    while stack:
        node = stack.pop()
        if node in seen:
            continue
        seen.add(node)
        stack.extend(reverse.get(node, ()))
    return seen


def reference_rules(reg, rel):
    """Rules that name `rel`, directly or as a Python module
    (`python -m unittest tests.x_y` registers tests/x_y.py). Rule text is
    searched literally and through one level of make-variable expansion,
    because sources are typically listed in `NAME := tests/... test.c`
    assignments that rules reference as `$(NAME)`."""
    patterns = [re.compile(r"(?<![\w./-])" + re.escape(rel) + r"(?![\w-])")]
    if rel.endswith(".py"):
        module = re.escape(rel[:-len(".py")].replace("/", "."))
        patterns.append(re.compile(r"(?<![\w.])" + module + r"(?![\w.])"))
    hits = []
    for rule in reg.rules:
        texts = [rule.text]
        texts.extend(reg.variables[v] for v in VAR_RE.findall(rule.text)
                     if v in reg.variables)
        if any(p.search(t) for p in patterns for t in texts):
            hits.append(rule)
    return hits


def ci_targets(reg):
    """Make/check_all.sh targets invoked by ci.yml, plus test files it runs
    directly (`python3 tools/x_test.py`). Comments, shell operators, quoted
    fragments and GitHub ${{ }} expressions are stripped before tokenizing."""
    names = set()
    for raw in reg.sources.get(CI_FILE, "").splitlines():
        line = raw.split("#", 1)[0]
        line = re.sub(r"\$\{\{[^}]*\}\}", " ", line)
        make = re.search(r"\bmake\s+(.*)", line)
        if make:
            segment = re.split(r"\s[0-9]*[|>&;#)]", make[1])[0]
            for word in segment.split():
                if word.startswith("-") or "=" in word or "$" in word \
                        or '"' in word or "'" in word:
                    continue
                if re.fullmatch(TARGET_NAME_RE, word):
                    names.add(word)
        names.update(re.findall(r"--target\s+([A-Za-z0-9][\w.-]*)", line))
        for word in re.findall(r"(?<![\w./-])((?:tests|tools|runtime)/[\w./-]+\.(?:py|c))", line):
            reg.ci_direct.add(word)
    return names


def closure(start, edges):
    seen, stack = set(), list(start)
    while stack:
        node = stack.pop()
        if node in seen:
            continue
        seen.add(node)
        stack.extend(edges.get(node, ()))
    return seen


def classify(root, reg, ci_reachable, rel):
    row = {"path": rel}
    known = KNOWN_MANUAL_TESTS.get(rel)
    if known:
        row["kind"] = known["kind"]
        row["delivered_by"] = known["delivered_by"]
        row["provenance"] = known["provenance"]
        row["evidence"] = known.get("evidence", "direct")
    if not (root / rel).is_file():
        row.update(status="MISSING", targets=[], ci_covered=False)
        return row
    for pattern in reg.wildcards:
        if fnmatch.fnmatchcase(rel, pattern):
            row.update(status="AUTO_WILDCARD", wildcard=pattern,
                       targets=sorted(reg.wildcard_targets))
            break
    else:
        hits = reference_rules(reg, rel)
        targets = set()
        for rule in hits:
            targets.update(rule.plain)
            targets.update(rule.artifacts)
        if targets:
            ancestors = reverse_reachable(reg, targets)
            targets |= ancestors
        if not targets:
            for directory, dtargets in sorted(reg.discover.items()):
                if rel.startswith(directory.rstrip("/") + "/"):
                    targets |= dtargets
        if not targets and rel in reg.ci_direct:
            row.update(status="REGISTERED", targets=["ci-direct"])
            row["ci_covered"] = True
            return row
        plain = sorted(t for t in targets if re.fullmatch(TARGET_NAME_RE, t))
        if plain:
            row.update(status="REGISTERED", targets=plain)
        else:
            row.update(status="MANUAL_ONLY" if known else "UNREGISTERED", targets=[])
    targets = set(row["targets"])
    if row["status"] in ("MANUAL_ONLY", "UNREGISTERED", "MISSING"):
        row["ci_covered"] = False
    else:
        row["ci_covered"] = bool(targets & ci_reachable)
    if known and row["status"] == "MANUAL_ONLY":
        row["command"] = known["command"]
        row["command_note"] = known["command_note"]
    return row


def heuristic_scan(root, exclude):
    """Filename-heuristic candidates; a triage aid, never a completeness claim."""
    out = []
    for base in ("tests", "runtime/src", "tools"):
        directory = root / base
        if not directory.is_dir():
            continue
        for path in sorted(directory.rglob("*")):
            if not path.is_file() or "__pycache__" in path.parts:
                continue
            rel = path.relative_to(root).as_posix()
            name = path.name
            if (name.endswith("_test.c") or name.startswith("test_")
                    or name.endswith("_test.py")) and rel not in exclude:
                out.append(rel)
    return out


def render(payload):
    lines = ["audited: %s | make targets: %d | ci invocations: %s" % (
        ", ".join(payload["audited_files"]), payload["make_targets_found"],
        " ".join(payload["ci_targets"]) or "(none)")]
    for row in payload["candidates"]:
        line = "%-14s %s" % (row["status"], row["path"])
        if row["targets"]:
            line += "  [targets: %s]" % ",".join(row["targets"])
        line += "  ci=%s" % ("yes" if row["ci_covered"] else "no")
        lines.append(line)
        if row["status"] == "MANUAL_ONLY":
            lines.append("    command: %s" % row["command"])
            if row.get("command_note"):
                lines.append("    note: %s" % row["command_note"])
            if row.get("evidence"):
                lines.append("    evidence: %s" % row["evidence"])
        elif row["status"] == "UNREGISTERED":
            lines.append("    no registration reference and no curated command; needs human triage")
        elif row["status"] == "MISSING":
            lines.append("    not present in the working tree")
    if payload["scan_heuristic"]:
        lines.append("scan mode: heuristic filename matches only; NOT a completeness claim")
    lines.append("RESULT %d candidate(s), %d gap(s)" % (
        len(payload["candidates"]), payload["gap_count"]))
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("paths", nargs="*",
                    help="candidate test files (default: the curated known list)")
    ap.add_argument("--candidate", action="append", default=[], metavar="PATH",
                    help="additional candidate to classify (repeatable)")
    ap.add_argument("--scan", action="store_true",
                    help="also report unregistered test-looking files (heuristic triage aid)")
    ap.add_argument("--json", action="store_true", dest="as_json", help="JSON output")
    args = ap.parse_args(argv)

    root = Path.cwd()
    try:
        reg = parse_registration(root)
    except SystemExit as exc:
        print(exc, file=sys.stderr)
        return 1
    ci_reachable = closure(ci_targets(reg), reg.edges)

    candidates = []
    for rel in list(args.paths) + list(args.candidate):
        rel = Path(rel).as_posix()
        candidates.append(rel[len("./"):] if rel.startswith("./") else rel)
    if not candidates:
        candidates = sorted(KNOWN_MANUAL_TESTS)
    rows, seen = [], set()
    for rel in candidates:
        if rel in seen:
            continue
        seen.add(rel)
        rows.append(classify(root, reg, ci_reachable, rel))
    if args.scan:
        for rel in heuristic_scan(root, seen):
            seen.add(rel)
            rows.append(classify(root, reg, ci_reachable, rel))

    gaps = sum(r["status"] in ("MANUAL_ONLY", "UNREGISTERED", "MISSING") for r in rows)
    payload = {
        "audited_files": list(MAKE_FILES) + [CI_FILE],
        "make_targets_found": len(reg.targets),
        "ci_targets": sorted(ci_targets(reg)),
        "candidates": rows,
        "gap_count": gaps,
        "scan_heuristic": bool(args.scan),
    }
    print(json.dumps(payload, indent=2) if args.as_json else render(payload))
    return 2 if gaps else 0


if __name__ == "__main__":
    sys.exit(main())
