"""Write or verify the standalone English edition of SuzEQ's built-in help."""
import argparse
import ast
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
GUIDE = ROOT / "docs/SuzEQ-2.0-User-Guide.md"


def book():
    # The topic list is an initializer with only nested lists and string literals.
    header = (ROOT / "source/ui/HelpContent.h").read_text(encoding="utf-8")
    data = header.split("vector<Topic> items ", 1)[1].split(";\n    return items", 1)[0]
    topics = ast.literal_eval(data.replace("{", "[").replace("}", "]"))
    assert len(topics) == len({row[0] for row in topics}) == 42
    assert sum(len(row[-1]) for row in topics) == 143
    out = ["# SuzEQ 2.0 User Guide", "",
           "Open **?** for Quick Help or choose **Settings → User Guide**. Search for a topic and choose **Show me** to follow along. The tour leaves your sound untouched. Close it to try a step. Turn off **Hover tips** in Settings if you prefer a quiet workspace.", "",
           "## A first listen", "",
           "Start with a stereo track at a comfortable volume. Click **+ New snapshot** to make a copy. Close the list, then double-click the graph near 6 kHz. Choose **Bell**. Set **Gain** to −2 dB and **Q** to 1. Click the point once to choose a channel.", "",
           "| Choice | What changes | What to listen for |", "|---|---|---|",
           "| Stereo | Both channels | The overall brightness |",
           "| Mid | The sum of left and right | A voice that sounds centred |",
           "| Side | The difference between left and right | The brightness of a wide reverb tail |", "",
           "If the same voice plays identically on both sides, subtracting it leaves silence. Try **Side** with **Solo** held down. Silence is normal on identical channels. A sound only on the left contributes to both Mid and Side. You cannot isolate a singer just by choosing Mid.", "",
           "Release **Solo** before judging the result. Compare your two snapshots with the double arrow. Listen to the whole mix and keep the smaller change if unsure.", "",
           "![Channel selection beside point 12 and different Mid and Side curves](visual-20/channels.png)", "",
           "In this example, the solid line shows Side. A different band cuts Mid. Watch the legend when you move a point or compare snapshots.", "",
           "## Find a task", ""]
    for group in dict.fromkeys(t[1] for t in topics):
        links = [f"[{title}](#topic-{key})" for key, g, title, *_ in topics if g == group]
        out.extend([f"**{group}**", "", " · ".join(links), ""])
    previous = None
    for key, group, title, intro, tip, tags, steps in topics:
        assert re.fullmatch(r"[a-zA-Z0-9]+", key)
        if previous != group:
            out.extend(["## " + group, ""])
            previous = group
        out.extend([f'<a id="topic-{key}"></a>', "", "### " + title, "", intro, ""])
        for n, (_, label, instruction) in enumerate(steps, 1):
            out.append(f"{n}. **{label}** — {instruction}")
        out.extend(["", "> " + tip, ""])
        if key == "about":
            out.extend(['<img src="../assets/VST.png" alt="VST® Compatible" width="92">', "",
                        "VST is a registered trademark of Steinberg Media Technologies GmbH.", ""])
        if key == "solo":
            out.extend(["![Side audition while sweeping in the compact view](visual-20/solo.png)", ""])
        if key == "ms":
            out.extend(["![The Mid/Side basics walkthrough](visual-20/guide.png)", ""])
    return "\n".join(out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--write", action="store_true")
    if parser.parse_args().write:
        GUIDE.write_bytes(book().encode("utf-8"))
    assert GUIDE.read_text(encoding="utf-8") == book(), "refresh with --write"
    print("PASS 42 topics and 143 steps match the in-product guide")
