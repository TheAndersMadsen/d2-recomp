"""Contain every generated artifact in the repository's ignored build/ tree."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


def destination(path: str | Path) -> Path:
    """Resolve existing symlinks and traversal before a generated write."""
    resolved = Path(path).resolve()
    if not resolved.is_relative_to(ROOT / "build"):
        raise ValueError(f"generated destination {path} resolves to {resolved}; "
                         "outputs must remain in this repository's ignored build/")
    return resolved
