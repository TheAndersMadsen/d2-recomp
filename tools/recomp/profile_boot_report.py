#!/usr/bin/env python3
"""Read bounded boot report counters; never execute or follow report paths.

Counts rank frequency, not CPU cost. LAST is a censored tail, not a sample
of the whole run. Output intentionally contains no FPS or per-frame ratios.
"""
from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import sys

MAX_REPORT_BYTES = 8 * 1024 * 1024
LAST = re.compile(r"(\d+) (\S+) ret=([0-9a-fA-F]{8}) args=\S* ret_eax=(?:[0-9a-fA-F]{8}|pending)")


def integer(value):
    if isinstance(value, bool) or not re.fullmatch(r"[0-9]+", str(value)):
        raise ValueError(f"expected nonnegative integer, got {value!r}")
    return int(value)


def profile_run(run):
    parsed = run.get('parsed') or {}
    counts = parsed.get('counts') or {}
    counts = {name: integer(value) for name, value in counts.items()}
    stats = parsed.get('stats') or {}
    total = integer(stats['import_calls']) if 'import_calls' in stats else None
    counted = sum(counts.values())
    warnings = []
    if total is None:
        warnings.append('No STATS import_calls denominator; coverage unknown.')
    elif counted != total:
        warnings.append('COUNT sum differs from STATS; snapshot may be incomplete or non-atomic.')
    ranked = [dict(import_name=name, calls=count,
                   share_of_recorded_counts=count / counted if counted else None)
              for name, count in sorted(counts.items(), key=lambda item: (-item[1], item[0]))]
    sites = Counter()
    sequences = []
    malformed = 0
    for record in parsed.get('last') or []:
        match = LAST.fullmatch(record.get('line', ''))
        if not match or integer(match[1]) != record.get('seq') or match[2] != record.get('import'):
            malformed += 1
            continue
        sequences.append(int(match[1]))
        sites[(match[2], match[3].lower())] += 1
    if malformed:
        warnings.append(f'{malformed} malformed LAST records excluded.')
    if len(set(sequences)) != len(sequences):
        raise ValueError('duplicate LAST sequence numbers')
    if total is not None and any(seq >= total for seq in sequences):
        warnings.append('LAST sequence outside STATS range; inconsistent snapshot.')
    ordered = sorted(sequences)
    tail = {
        'scope': 'retained terminal calls only; return addresses are not stacks or whole-run site counts',
        'records': len(sequences), 'malformed_records': malformed,
        'first_sequence': min(sequences) if sequences else None,
        'last_sequence': max(sequences) if sequences else None,
        'contiguous': all(b == a + 1 for a, b in zip(ordered, ordered[1:])) if sequences else None,
        'sites': [dict(import_name=name, return_address=address, retained_calls=count)
                  for (name, address), count in sorted(sites.items(), key=lambda item: (-item[1], item[0]))],
    }
    inputs = None
    for line in parsed.get('input') or []:
        match = re.fullmatch(r'INPUT-STATS steps=(\d+) executed=(\d+)', line)
        if match:
            inputs = dict(steps=int(match[1]), executed=int(match[2]))
    return {
        'plan': run.get('plan'), 'status': run.get('status'), 'rc': run.get('rc'),
        'blocker': parsed.get('blocker'),
        'configured_timeout_s': run.get('timeout_s'),
        'timing_scope': 'configured timeout is not CPU time or a measured rendering interval',
        'import_calls': total, 'count_sum': counted,
        'unaccounted_calls': total - counted if total is not None else None,
        'counts_match_total': counted == total if total is not None else None,
        'ranked_counts': ranked, 'tail': tail, 'input_steps': inputs,
        'presentation': {'stretchblt_calls': counts.get('GDI32!StretchBlt'),
                         'frame_record': parsed.get('frame'),
                         'scope': 'import invocations and reported captures; no per-frame attribution'},
        'warnings': warnings,
    }


def profile_report(path):
    with Path(path).open('rb') as stream:
        raw = stream.read(MAX_REPORT_BYTES + 1)
    if len(raw) > MAX_REPORT_BYTES:
        raise ValueError(f'report exceeds {MAX_REPORT_BYTES} byte limit')
    report = json.loads(raw)
    runs = report.get('runs')
    if not isinstance(runs, list) or not runs:
        raise ValueError('report requires a nonempty runs list')
    return {'schema_version': 1, 'report_sha256': hashlib.sha256(raw).hexdigest(),
            'report_bytes': len(raw),
            'scope': 'frequency accounting only; no CPU timing, FPS, or whole-game performance claim',
            'runs': [profile_run(run) for run in runs]}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report', type=Path)
    args = parser.parse_args(argv)
    try:
        result = profile_report(args.report)
    except (OSError, ValueError, TypeError, AttributeError, KeyError) as exc:
        print(f'profile_boot_report: {exc}', file=sys.stderr)
        return 2
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0


if __name__ == '__main__':
    sys.exit(main())
