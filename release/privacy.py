"""Block common personal identifiers in first-party distribution files."""
from pathlib import Path
from hashlib import sha256
import re

CONTACT = "https://discord.com/invite/PeJfSu767P"
APPROVED = {CONTACT, "https://opensource.org/license/agpl-3-0",
            "https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist"}
ROOT = Path(__file__).resolve().parents[1]
EMAIL = re.compile(rb"[\w.+%-]{1,64}@[\w.-]{1,100}\.[A-Za-z]{2,20}\b")
PERSONAL = re.compile(rb"(?i)(?:[a-z]:[\\/]+(?:users|documents and settings)[\\/]|"
                      rb"/(?:home|users)/|file:///|mailto:|\\OneDrive\b|/OneDrive\b|"
                      rb"-----BEGIN [\w ]*PRIVATE KEY|github_pat_|gh[pousr]_[a-z0-9]{30})")
URL = re.compile(r"""https?://[^\s"'<>]+""", re.I)


def check(name, data, binary=False):
    # Also inspect UTF-16 paths and literal build paths embedded in compiled code.
    if binary:
        # Only the complete reviewed notices may include third-party contact details.
        notices = (ROOT/"release/Third-party notices.txt").read_bytes()
        if sha256(notices).hexdigest() == "44765ced1eeb8be0ecf51848397528330cbaf8bfffce2fd63ab5776f3acdbce7":
            data = data.replace(notices, b"\0")
        # Keep adjacent literals separate. JUCE includes bare URI scheme names.
        strings = re.findall(rb"[ -~]{6,}", data)
        strings.extend(s[::2] for s in re.findall(rb"(?:[ -~]\x00){6,}", data))
        flat = b"\n".join(s for s in strings if s not in (b"file:///", b"mailto:"))
    else:
        flat = data
    if PERSONAL.search(flat) or any(EMAIL.search(flat, max(0, m.start()-64), m.start()+124)
                                    for m in re.finditer(rb"@[\w.-]{1,100}\.[a-zA-Z]{2}", flat)):
        raise ValueError(f"{name}: possible personal data, review locally")
    local = str(ROOT).lower()
    if any(p.encode() in flat.lower() for p in (local, local.replace("\\", "/"))):
        raise ValueError(f"{name}: local build path")
    if not binary:
        text = data.decode("utf-8")
        if any(link not in APPROVED for link in URL.findall(text)):
            raise ValueError(f"{name}: unapproved link")
        for line in text.splitlines():
            if "parametric EQ by " in line and "parametric EQ by Wiseman." not in line:
                raise ValueError(f"{name}: unexpected credit")


def sources():
    logo = (ROOT/"assets/VST.png").read_bytes()
    if sha256(logo).hexdigest() != "2d0e52b5ab2e08b147d82f8d19362477af7cc52eeb96b34e9a3cb869df13371e":
        raise ValueError("review VST logo and image metadata")
    for path in [*ROOT.joinpath("source").rglob("*"), *ROOT.joinpath("cmake").rglob("*"),
                 ROOT/"CMakeLists.txt", ROOT/"docs/SuzEQ-2.0-User-Guide.md", ROOT/"release/Read me.txt"]:
        if path.is_file():
            check(path.relative_to(ROOT), path.read_bytes())
    for name in ("channels", "solo", "guide"):
        data = (ROOT/"docs/visual-20"/(name+".png")).read_bytes()
        offset = 8
        while offset < len(data):
            if data[offset+4:offset+8] in (b"tEXt", b"zTXt", b"iTXt", b"eXIf"):
                raise ValueError(f"{name}: inspect image metadata")
            offset += 12 + int.from_bytes(data[offset:offset+4], "big")


if __name__ == "__main__":
    sources()
    print("PASS first-party source, manual, illustration metadata and readme")
