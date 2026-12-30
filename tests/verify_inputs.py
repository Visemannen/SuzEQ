"""Verify the bundled build inputs from any Windows checkout, without network access."""
from hashlib import sha256
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
JUCE = ROOT / "third_party/JUCE"


def verify():
    manifest = (JUCE.parent / "JUCE.sha256").read_text(encoding="utf-8").splitlines()
    actual = {p.relative_to(JUCE).as_posix() for p in JUCE.rglob("*") if p.is_file()}
    for line in manifest:
        digest, name = line.split("  ", 1)
        if name not in actual or sha256((JUCE / name).read_bytes()).hexdigest() != digest:
            raise ValueError(f"Missing, duplicate or changed JUCE file: {name}")
        actual.remove(name)
    if actual:
        raise ValueError(f"Unexpected JUCE files: {sorted(actual)[:3]}")
    if not re.search(r"project\(JUCE VERSION 8\.0\.12\b", (JUCE / "CMakeLists.txt").read_text()):
        raise ValueError("Check JUCE version")
    print(f"PASS JUCE 8.0.12, {len(manifest)} verified files", flush=True)
    for script in ("release/privacy.py", "release/notices.py", "tests/guide_book.py"):
        subprocess.run([sys.executable, "-B", script], cwd=ROOT, check=True)


if __name__ == "__main__":
    verify()
