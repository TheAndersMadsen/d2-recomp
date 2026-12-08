"""Fresh-checkout portability of the registry verifier (w32-registry-portable).

The accepted wave26 evidence is sealed under gitignored
build/w26-registry-reload/ (verify.py / verify_final.py), which a fresh
checkout cannot rerun. These tests prove the *verifier* itself is portable:
staging exactly the repo's tracked files (plus the pending authored wave26
test, if the orchestrator has not committed it yet) into a unique per-run
tree under build/w32-registry-portable/ is enough to compile the exact
production codec verbatim and rerun the full roundtrip closure — 72
typed-registry roundtrips (types 0..11 x six payload shapes), legacy seed
forms, and the unsupported/malformed/oversize/export-error rejections —
with no priv/ game bytes, no private scripts, no boot, and no
runtime/Makefile changes. Compilers run sequentially (one at a time).

Run: python3 tests/astra_wave32/test_registry_verifier_portability.py
"""
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
WAVE26 = 'tests/astra_wave26/test_registry_roundtrip.py'
RECIPE = 'docs/fleet/REGISTRY_VERIFICATION_RECIPE.md'
STAGE_ROOT = ROOT / 'build/w32-registry-portable'
# Anchors the wave26 test uses to lift the production codec out of
# boot_probe.c; asserted up front so drift gets a clear message here instead
# of an opaque slice failure inside the staged run.
CODEC_ANCHORS = ('static FILE           *g_reglog;', '/* Optional: the guest')
PASS_LINE = ('PASS exact type/length/bytes: 72 roundtrips; legacy forms; '
             'malformed/unsupported/oversize rejection')


def git(*args):
    return subprocess.run(['git', *args], cwd=ROOT, capture_output=True,
                          text=True, check=False)


class RegistryVerifierPortability(unittest.TestCase):
    def setUp(self):
        STAGE_ROOT.mkdir(parents=True, exist_ok=True)

    def stage_tracked_tree(self):
        """Copy the tracked files (current worktree contents) into a unique
        per-run tree — the model of a fresh checkout once the pending
        authored test files are committed. Ignored build/ and priv/ never
        copy, so nothing private can leak into the staged verification."""
        stage = pathlib.Path(tempfile.mkdtemp(prefix='fresh-', dir=STAGE_ROOT))
        listing = git('ls-files', '-z')
        self.assertEqual(listing.returncode, 0, listing.stderr)
        notes, copied = [], 0
        for rel in listing.stdout.split('\0'):
            if not rel:
                continue
            dst = stage / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            try:
                shutil.copy2(ROOT / rel, dst)
            except FileNotFoundError:
                # A concurrent fleet agent churned this tracked file
                # mid-copy. Registry-relevant inputs are asserted below, so
                # a vanished file is outside the verifier dependency set.
                notes.append('vanished during copy: %s' % rel)
            else:
                copied += 1
        pending = not (stage / WAVE26).exists()
        if pending:
            # The authored wave26 test is still awaiting its orchestrator
            # commit; a fresh checkout will carry it. Copy it in and record
            # the transitional deviation instead of pretending.
            dst = stage / WAVE26
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(ROOT / WAVE26, dst)
            notes.append('pending commit, copied from worktree: %s' % WAVE26)
        if notes:
            (stage / 'STAGING-NOTES.txt').write_text(
                '\n'.join(notes) + '\n')
        for rel in ('platform/host/boot_probe.c', 'tools/recomp/run_boot.py'):
            self.assertTrue((stage / rel).is_file(),
                            'staged tree missing %s' % rel)
        return stage, copied, pending

    def test_roundtrip_closure_runs_from_tracked_files_only(self):
        source = (ROOT / 'platform/host/boot_probe.c').read_text()
        for anchor in CODEC_ANCHORS:
            self.assertIn(anchor, source,
                          'boot_probe.c codec anchor drifted; the wave26 '
                          'lift would fail in a fresh checkout')
        stage, copied, pending = self.stage_tracked_tree()
        try:
            proc = subprocess.run([sys.executable, WAVE26], cwd=stage,
                                  capture_output=True, text=True, timeout=900)
        except subprocess.TimeoutExpired:
            self.fail('staged wave26 run hung; tree kept at %s' % stage)
        if proc.returncode != 0:
            self.fail('staged fresh-checkout run failed rc=%d; tree kept at '
                      '%s\nstdout:\n%s\nstderr:\n%s'
                      % (proc.returncode, stage, proc.stdout, proc.stderr))
        self.assertEqual(proc.stdout.count(PASS_LINE), 2,
                         'expected one PASS per compiler (gcc, clang)')
        # unittest prints its progress summary to stderr
        self.assertIn('Ran 2 tests', proc.stderr)
        self.assertIn('OK', proc.stderr)
        shutil.rmtree(stage, ignore_errors=True)
        print('staged fresh tree: %d tracked files%s; wave26 closure OK'
              % (copied, ' + pending authored test' if pending else ''))

    def test_recipe_inputs_tracked_and_private_scripts_optional(self):
        # Everything the recipe's required steps touch must survive a fresh
        # checkout: tracked in git, or authored files that exist right now.
        for rel in ('platform/host/boot_probe.c', 'tools/recomp/run_boot.py',
                    'tools/repo_guard.py'):
            self.assertEqual(git('ls-files', '--error-unmatch', rel).returncode,
                             0, '%s must stay tracked' % rel)
        self.assertTrue((ROOT / WAVE26).is_file())
        # The private deep verifier and game bytes really are ignored —
        # exactly why the recipe must not list them as required steps.
        for rel in ('build/w26-registry-reload/verify_final.py', 'priv/'):
            self.assertEqual(git('check-ignore', '-q', rel).returncode, 0,
                             '%s must stay gitignored' % rel)
        # Every python3 command the recipe lists at line start must reference
        # a repo path that exists, except optional private build//priv/
        # evidence, which the recipe marks as unavailable in a fresh checkout.
        doc = ROOT / RECIPE
        self.assertTrue(doc.is_file(), 'recipe doc missing: %s' % RECIPE)
        for line in doc.read_text().splitlines():
            m = re.match(r'python3 (\S+)', line.strip())
            if not m or m.group(1).startswith('-'):
                continue
            target = ROOT / m.group(1)
            self.assertTrue(target.is_file()
                            or m.group(1).startswith(('build/', 'priv/')),
                            'recipe names missing %s' % m.group(1))


if __name__ == '__main__':
    unittest.main(verbosity=2)
