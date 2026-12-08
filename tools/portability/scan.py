#!/usr/bin/env python3
"""Heuristic portability inventory, not a C parser or an iOS certification.

Reports locations and rule names only: generated/proprietary source text is
never copied into the report. Preprocessor guards are deliberately not evaluated.
"""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import tokenize

ROOT = Path(__file__).resolve().parents[2]
# Predecessor artifacts live under build/ios-portability; the wave12 owner
# writes under build/w12-portability. Both are ignored and accepted here.
OUTPUT_PARENTS = ('build/ios-portability', 'build/w12-portability')

RULES = (
    ("pointer-narrow", "review", r"\(\s*(?:u?int32_t|unsigned(?:\s+int)?)\s*\)\s*\(\s*(?:u?intptr_t)\s*\)"),
    ("fixed-address", "high", r"\b(?:MAP_FIXED(?:_NOREPLACE)?|MAP_32BIT)\b"),
    ("executable-memory", "high", r"\b(?:PROT_EXEC|MAP_JIT)\b"),
    ("vm-reservation", "review", r"\b(?:mmap|mprotect|madvise|vm_allocate|mach_vm_allocate)\s*\(|\b(?:MAP_NORESERVE|D2R_SPACE_BYTES)\b"),
    ("process-launch", "high", r"\b(?:fork|vfork|exec[lv]p?e?|system|popen|posix_spawnp?)\s*\("),
    ("dynamic-loading", "review", r"\b(?:dlopen|dlsym)\s*\("),
    ("signals", "review", r"\b(?:sigaction|sigaltstack|signal|setjmp|longjmp|sigsetjmp|siglongjmp)\s*\("),
    ("linux-api", "review", r"\b(?:epoll_\w+|eventfd|timerfd_\w+|pthread_setname_np|pthread_condattr_setclock)\s*\(|/proc/|\bCLOCK_(?:BOOTTIME|MONOTONIC_RAW)\b"),
    ("native-thread-stack", "review", r"\b(?:pthread_create|SDL_CreateThread(?:WithProperties)?|pthread_attr_setstacksize)\s*\("),
    ("host-long-double", "review", r"\blong\s+double\b|\bLDBL_\w+\b"),
    ("fp80-double-bridge", "review", r"\bd2r_(?:f80_to_d|d_to_f80)\s*\("),
    ("alignment-cast", "review", r"\(\s*(?:const\s+)?(?:u?int(?:16|32|64)_t|float|double)\s*\*\s*\)"),
    ("filesystem", "review", r"\b(?:fopen|freopen|open|openat|flock|fcntl|chdir|getcwd|realpath)\s*\("),
    ("sdl-lifecycle", "review", r"\b(?:SDL_AppEvent|SDL_AddEventWatch|SDL_SetEventFilter|SDL_PollEvent|SDL_Init|SDL_CreateWindow|SDL_CreateRenderer)\s*\("),
)


def without_comments(source, python=False):
    if python:
        # Preserve strings: the lifter's C emit templates live inside them.
        lines = source.splitlines(keepends=True)
        for token in tokenize.generate_tokens(io.StringIO(source).readline):
            if token.type == tokenize.COMMENT:
                row, col = token.start
                end = token.end[1]
                lines[row - 1] = lines[row - 1][:col] + ' ' * (end - col) + lines[row - 1][end:]
        return ''.join(lines)
    token = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|//[^\n]*|/\*[\s\S]*?\*/')
    return token.sub(lambda m: re.sub(r'[^\n]', ' ', m[0]) if m[0].startswith(('/', '/*')) else m[0], source)


def scan_text(source, path):
    clean = without_comments(source, str(path).endswith('.py'))
    hits = []
    for rule, level, pattern in RULES:
        seen = set()
        for match in re.finditer(pattern, clean):
            line = clean.count('\n', 0, match.start()) + 1
            if line not in seen:
                hits.append(dict(path=str(path), line=line, rule=rule, level=level))
                seen.add(line)
    return sorted(hits, key=lambda h: (h['line'], h['rule']))


def generated_sample(root=ROOT, count=3):
    paths = sorted((root / 'build/game/src').glob('game_[0-9]*.c'))
    if count <= 0 or not paths:
        return []
    if count == 1:
        return paths[:1]
    return [paths[i] for i in sorted({i * (len(paths) - 1) // (count - 1) for i in range(count)})]


def inventory(root=ROOT, samples=3):
    paths = []
    for folder in ('runtime', 'platform/host', 'platform/apple'):
        paths.extend(p for p in (root / folder).rglob('*') if p.suffix in ('.c', '.h', '.m', '.mm'))
    paths.append(root / 'tools/recomp/pcodelift.py')
    paths.extend(generated_sample(root, samples))
    return sorted(set(paths))


def report(paths, root=ROOT):
    result = dict(schema=1, caveat='Heuristic; guards not evaluated; review hits manually.', files=[], findings=[])
    for path in paths:
        data = path.read_bytes()
        try:
            label = str(path.relative_to(root))
        except ValueError:
            label = str(path)
        result['files'].append(dict(path=label, sha256=hashlib.sha256(data).hexdigest(), bytes=len(data)))
        result['findings'].extend(scan_text(data.decode('utf-8'), label))
    return result


def valid_output(dest):
    return any(dest.is_relative_to(ROOT / p) for p in OUTPUT_PARENTS)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('paths', nargs='*', type=Path)
    ap.add_argument('--samples', type=int, default=3)
    ap.add_argument('--out', type=Path)
    ap.add_argument('--fail-high', action='store_true', help='Fail on high-risk hits, including guarded/development code.')
    args = ap.parse_args()
    data = report(args.paths or inventory(samples=args.samples))
    payload = json.dumps(data, indent=2) + '\n'
    if args.out:
        dest = args.out.resolve()
        if not valid_output(dest):
            ap.error('Reports must remain under build/ios-portability/ or build/w12-portability/')
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(payload)
        print(f"scan: {len(data['files'])} files, {len(data['findings'])} review hits; {dest}")
    else:
        print(payload, end='')
    return int(args.fail_high and any(h['level'] == 'high' for h in data['findings']))


if __name__ == '__main__':
    raise SystemExit(main())
