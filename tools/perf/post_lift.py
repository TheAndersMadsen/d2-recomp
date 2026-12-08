"""Post-lift hook for the fleet difftest owner's --post-lift interface.

Only unsigned math is gated here. Width-specialized stores need a separate
write-trace observer in the oracle harness before using the prefix gate.
"""
import hashlib
import importlib.util
from pathlib import Path

SOURCE = Path(__file__).with_name("run.py")
SPEC = importlib.util.spec_from_file_location("perf_transform", SOURCE)
TRANSFORM = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(TRANSFORM)
SOURCE_SHA = hashlib.sha256(SOURCE.read_bytes()).hexdigest()


def unsigned_math(text, entry):
    del entry
    candidate, count = TRANSFORM.inline_unsigned_math(text)
    return f"/* perf transform {SOURCE_SHA}; unsigned math rewrites {count} */\n" + candidate
