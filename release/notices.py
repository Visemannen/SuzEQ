"""Assemble notices from the same JUCE modules as the Windows build."""
from pathlib import Path
import argparse
import re

DEST = Path(__file__).with_name("Third-party notices.txt")


def notices(juce):
    def source(path, start="", end=""):
        body = (juce / "modules" / path).read_text(encoding="utf-8-sig")
        a = body.index(start) if start else 0
        b = body.index(end, a) if end else len(body)
        return "\n".join(line.rstrip() for line in body[a:b].strip().splitlines())

    if not re.search(r"version:\s+8\.0\.12\b", source("juce_core/juce_core.h")):
        raise ValueError("review dependencies before changing the JUCE version")
    parts = [
        "SuzEQ 2.0  /  Third-party notices\n\n"
        "The Windows VST3 build uses JUCE 8.0.12. These notices cover components\n"
        "of the framework and its bundled dependencies. Some components may be\n"
        "unused in this build. Their terms apply to the respective components.\n"
        "https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md\n"
        "https://juce.com/legal/juce-8-licence/\n\n"
        "This software is based in part on the work of the Independent JPEG Group.",
    ]
    def add(title, body):
        if len(body) < 300 or "copyright" not in body.lower():
            raise ValueError("incomplete notice for " + title)
        parts.append(title + "\n" + "=" * len(title) + "\n\n" + body)

    add("Steinberg VST 3 SDK", source("juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt"))
    add("HarfBuzz", source("juce_graphics/fonts/harfbuzz/COPYING"))
    add("SheenBidi", "Copyright (C) 2014-2025 Muhammad Tayyab Akram\n\n" +
        source("juce_graphics/unicode/sheenbidi/LICENSE"))
    add("Independent JPEG Group", source("juce_graphics/image_formats/jpglib/README",
                                         "\nLEGAL ISSUES\n", "\nREFERENCES\n"))
    add("libpng", source("juce_graphics/image_formats/pnglib/LICENSE"))
    add("zlib", source("juce_core/zip/zlib/README", "Copyright notice:"))
    add("FLAC", source("juce_audio_formats/codecs/flac/Flac Licence.txt", "libFLAC - Free"))
    add("Ogg Vorbis", source("juce_audio_formats/codecs/oggvorbis/Ogg Vorbis Licence.txt",
                            "Copyright (c) 2002"))
    add("OpenGL headers (GLEW, Mesa and Khronos)", source("juce_opengl/opengl/juce_gl.h",
                                                         "// BEGIN_GLEW_LICENSE", "#if defined (__gl_h_)"))
    return ("\n\n\n".join(parts) + "\n").encode("utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--juce", type=Path, default=Path(__file__).resolve().parents[1]/"third_party/JUCE")
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    data = notices(args.juce)
    if args.write:
        DEST.write_bytes(data)
    if data != DEST.read_text(encoding="utf-8").encode("utf-8"):
        raise ValueError("notice mismatch")
    print("PASS notices match the JUCE dependency texts")
