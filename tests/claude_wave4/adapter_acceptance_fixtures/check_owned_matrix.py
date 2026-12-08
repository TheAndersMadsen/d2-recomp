#!/usr/bin/env python3
"""Run the five integrator-owned C tests at O0, O2, and ASan+UBSan.

Reuse the acceptance driver's source lists, pinned sanitizer environment,
process-group timeouts, stale-binary refusal, and input fingerprints.
This is a focused adapter matrix, not the whole integration gate.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tests/glm_wave1"))
import integration_acceptance as driver

OWNED = ("kernel32_memory", "kernel32_process", "misc_adapter",
         "user32_adapter", "glm_process_adapter")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--outdir", type=Path, default=ROOT / "build/sol-adapter-check/verify/matrix-final")
    parser.add_argument("--real-image", type=Path, help="also check the supplied PE import table in every misc variant")
    args = parser.parse_args()
    driver.configure(args.outdir)
    driver.LOGS.mkdir(parents=True, exist_ok=True)
    image = args.real_image.resolve() if args.real_image else None
    checks = []
    for mode, sanitize in (("plain", False), ("O2", False), ("sanitize", True)):
        for lane in OWNED:
            spec = dict(driver.C_TESTS[lane])
            if mode == "O2":
                spec["cflags"] = [*spec.get("cflags", []), "-O2"]
            name = lane + "_" + mode

            def run(result, deadline, name=name, lane=lane, spec=spec, sanitize=sanitize):
                driver.compile_and_run(result, name, spec, sanitize, deadline)
                if result.status == "PASS" and lane == "misc_adapter" and image:
                    binary = name + ("_asan" if sanitize else "")
                    command = [str(driver.LOGS / binary), "--real-image", str(image)]
                    child = driver.run_cmd(command, deadline, driver.LOGS / (binary + ".real.log"))
                    seconds = result.seconds
                    driver.apply_run(result, child)
                    result.seconds += seconds

            def inputs(deadline, lane=lane, spec=spec):
                return [*driver.c_inputs(spec, deadline), Path(__file__), Path(driver.__file__),
                        *([image] if image and lane == "misc_adapter" else [])]

            checks.append({"name": name, "tag": mode, "fn": run, "timeout": 420,
                           "inputs": inputs, "depends": [], "scratch": []})
    before = driver.area_snapshot()
    results, _ = driver.execute(checks)
    stable = before == driver.area_snapshot()
    code = driver.exit_code(results, stable)
    report = {"scope": "five owned C tests; not the full integration gate", "cc": driver.CC,
              "stable": stable, "exit_code": code, "results": [r.as_dict() for r in results]}
    (driver.OUT / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    passed = sum(r.status == "PASS" for r in results)
    print(f"Owned adapter matrix: {passed}/15 PASS; tree {'STABLE' if stable else 'UNSTABLE'}; exit {code}")
    return code


if __name__ == "__main__":
    raise SystemExit(main())
