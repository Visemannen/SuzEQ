"""Stage an uninstalled 2.0 Windows bundle. Keep every earlier candidate."""
import argparse
from base64 import b64encode
from html import escape
from hashlib import sha256
from pathlib import Path
import json
import re
import runpy
import struct
import zipfile

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "out"
BUNDLE = OUT/"plugin/SuzEQ_artefacts/Release/VST3/SuzEQ.vst3"
NAME = "SuzEQ-2.0-Windows-x64"
MODULE = "Contents/x86_64-win/SuzEQ.vst3"
INFO = "Contents/Resources/moduleinfo.json"


def offline_guide():
    """Render the restricted, generated manual format without remote content."""
    docs = ROOT/"docs"
    book = (docs/"SuzEQ-2.0-User-Guide.md").read_text(encoding="utf-8")
    page = ['''<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>SuzEQ 2.0 User Guide</title>
<style>
*{box-sizing:border-box}html{background:#f7f6f1;color:#233c39;font:17px/1.6 system-ui,sans-serif}
body{max-width:54rem;margin:0 auto;padding:1.5rem clamp(1rem,5vw,3rem) 4rem}
h1,h2,h3{line-height:1.2;letter-spacing:-.02em;break-after:avoid}
h1{font-size:clamp(2rem,6vw,3.35rem);margin:.35em 0}
h2{font-size:1.8rem;border-top:3px solid #146256;padding-top:.7em;margin-top:2em}
h3{font-size:1.4rem;color:#125b50}:target h3{border-left:4px solid #d9793e;padding-left:.6em}
a{color:#095e56;text-underline-offset:.2em}
a:focus-visible{outline:3px solid #bf5719}img{width:100%;height:auto;display:block;margin:1.5em 0}
table{width:100%;border-collapse:collapse;font-size:.95em}th,td{text-align:left;padding:.5em;border-bottom:1px solid #b5c8bf;vertical-align:top}
th{background:#dcece6}aside{background:#f8eadd;padding:.75em 1em;border-left:3px solid #ca692d}
article{border-bottom:1px solid #c5d3cf;padding-bottom:1em;scroll-margin-top:1em}
li{margin-bottom:.55em}small{display:block;margin-top:1em}
@media print{html{background:white;font-size:10pt}article,table,img{break-inside:avoid}small{display:none}}
</style><body><a href="#tasks">Find a task</a>''']
    def inline(text):
        text = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", escape(text))
        return re.sub(r"\[([^\]]+)\]\(#(topic-\w+)\)", r'<a href="#\2">\1</a>', text)

    article = False
    listing = False
    table = False
    for line in filter(None,book.splitlines()):
        step = re.fullmatch(r"\d+\. (.+)",line)
        anchor = re.fullmatch(r'<a id="(topic-\w+)"></a>',line)
        image = re.fullmatch(r"!\[(.*)\]\(visual-20/(\w+\.png)\)",line)
        if listing and not step:
            page.append("</ol>")
            listing = False
        if table and not line.startswith("|"):
            page.append("</table>")
            table = False
        if article and (anchor or line.startswith("## ")):
            page.append('<small><a href="#tasks">Back to index</a></small></article>')
            article = False
        if anchor:
            page.append(f'<article id="{anchor[1]}">')
            article = True
        elif line == '<img src="../assets/VST.png" alt="VST® Compatible" width="92">':
            data = b64encode((ROOT/"assets/VST.png").read_bytes()).decode("ascii")
            page.append(f'<img alt="VST® Compatible" style="width:92px" src="data:image/png;base64,{data}">')
        elif image:
            data = b64encode((docs/"visual-20"/image[2]).read_bytes()).decode("ascii")
            page.append(f'<img alt="{escape(image[1])}" src="data:image/png;base64,{data}">')
        elif line.startswith("|"):
            if line.startswith("|---"):
                continue
            tag = "td" if table else "th"
            if not table:
                page.append("<table>")
                table = True
            cells = (f"<{tag}>{inline(v.strip())}</{tag}>" for v in line.strip("|").split("|"))
            page.append("<tr>"+"".join(cells)+"</tr>")
        elif line.startswith("#"):
            prefix, title = line.split(" ",1)
            level = len(prefix)
            dest = ' id="tasks"' if title=="Find a task" else ""
            page.append(f"<h{level}{dest}>{inline(title)}</h{level}>")
        elif step:
            if not listing:
                page.append("<ol>")
                listing = True
            page.append(f"<li>{inline(step[1])}</li>")
        elif line.startswith("> "):
            page.append(f"<aside>{inline(line[2:])}</aside>")
        else:
            page.append(f"<p>{inline(line)}</p>")
    page.append('<small><a href="#tasks">Back to index</a></small></article></body></html>')
    result = "\n".join(page)
    topics = re.findall(r'<article id="([^"]+)"',result)
    links = re.findall(r'href="#(topic-\w+)"',result)
    if (len(set(topics))!=42 or sorted(links)!=sorted(topics) or len(topics)!=42
            or result.count("<li>")!=143 or result.count("<img ")!=4
            or listing or table or not article or 'id="tasks"' not in result):
        raise ValueError("incomplete offline guide")
    return result.encode("utf-8")


def contents():
    privacy = runpy.run_path(str(ROOT/"release/privacy.py"))
    privacy["sources"]()
    module = (BUNDLE/MODULE).read_bytes()
    info = (BUNDLE/INFO).read_bytes()
    # Steinberg's moduleinfo writer emits trailing commas.
    meta = json.loads(re.sub(rb",(\s*[}\]])",rb"\1",info))
    if meta["Factory Info"]["URL"] != privacy["CONTACT"] or meta["Factory Info"]["E-Mail"]:
        raise ValueError("unexpected developer contact")
    privacy["check"]("module metadata", info)
    privacy["check"]("VST3", module, binary=True)
    expected = {"Audio Module Class":"ABCDEF019182FAEB57697365537A4551",
                "Component Controller Class":"ABCDEF011234ABCD57697365537A4551"}
    classes = meta["Classes"]
    if (len(classes)!=2 or {c["Category"]:c["CID"] for c in classes}!=expected
            or any(c["Name"]!="SuzEQ" or c["Version"]!="2.0.0" for c in [meta,*classes])
            or meta["Factory Info"]["Vendor"]!="Wiseman" or any(c["Vendor"]!="Wiseman" for c in classes)):
        raise ValueError("unexpected module identity")
    offset = struct.unpack_from("<I",module,60)[0]
    if module[:2]!=b"MZ" or module[offset:offset+6]!=b"PE\0\0\x64\x86":
        raise ValueError("expected Windows x64")
    if (b"About SuzEQ  2.0\0" not in module or b"SuzEQ  /  v2.0\0" not in module
            or any(label in module for label in (b"SuzEQ 1.1 Test", b"SuzEQ 2.0 Test", b"2.0 RC"))
            or "2.0.0\0".encode("utf-16le") not in module):
        raise ValueError("unexpected About text or Windows version")
    readme = (ROOT/"release/Read me.txt").read_bytes()
    notices = (ROOT/"release/Third-party notices.txt").read_bytes()
    licence = (ROOT/"LICENSE").read_bytes()
    if any(blob not in module for blob in (notices, licence, (ROOT/"assets/VST.png").read_bytes())):
        raise ValueError("missing embedded About resources")
    credit = "© 2026 Shaun Wiseman"
    owner = credit.split(" ", 2)[2]
    # The About label is UTF-8. Windows stores LegalCopyright as UTF-16.
    for enc in ("utf-8", "utf-16le"):
        label = credit.encode(enc)
        if module.count(label) != 1 or owner.encode(enc) in module.replace(label, b"") or owner.encode(enc) in info:
            raise ValueError("unexpected copyright or vendor attribution")
    if any(s not in readme for s in (b"SuzEQ 2.0 Test",b"SuzEQ 1.1 Test",b"MSVCP140_ATOMIC_WAIT.dll",b"User Guide.html")):
        raise ValueError("missing migration, runtime or help instructions")
    if any(s not in notices for s in (b"Steinberg Media Technologies",b"Independent JPEG Group",
                                      b"HarfBuzz",b"SheenBidi",b"libpng",b"Xiph",b"Khronos")):
        raise ValueError("missing third-party notices")
    return {"SuzEQ.vst3/"+MODULE: module, "SuzEQ.vst3/"+INFO: info,
            "Read me.txt": readme, "User Guide.html": offline_guide(),
            "Third-party notices.txt": notices, "LICENSE": (ROOT/"LICENSE").read_bytes(),
            "NOTICE.md": (ROOT/"NOTICE.md").read_bytes()}


def verify(package, files, extract=False):
    dest=package.parent
    with zipfile.ZipFile(package) as z:
        if sorted(z.namelist()) != sorted(files) or z.testzip() is not None:
            raise ValueError("invalid archive")
        for name,data in files.items():
            if z.read(name)!=data:
                raise ValueError("archive content mismatch: "+name)
        if extract:
            z.extractall(dest/"unpacked")
    actual={p.relative_to(dest/"unpacked").as_posix() for p in (dest/"unpacked").rglob("*") if p.is_file()}
    if actual!=set(files):
        raise ValueError("unexpected unpacked content")
    for name, data in files.items():
        if (dest/"unpacked"/name).read_bytes() != data:
            raise ValueError("extracted file mismatch: "+name)
    checksums = [f"{sha256(package.read_bytes()).hexdigest()}  {package.name}"]
    checksums += [f"{sha256(data).hexdigest()}  unpacked/{name}" for name,data in files.items()]
    text="\n".join(checksums)+"\n"
    if extract:
        (dest/"SHA256.txt").write_text(text, encoding="utf-8")
    elif (dest/"SHA256.txt").read_text(encoding="utf-8")!=text:
        raise ValueError("checksum mismatch")
    print(package, *checksums, sep="\n")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify",action="store_true",help="Recheck the current local package without writing")
    args=parser.parse_args()
    files=contents()
    # A new module, metadata file or guide gets a separate staging directory.
    tag=sha256(b"".join(sha256(data).digest() for data in files.values())).hexdigest()[:16]
    dest=OUT/"release"/(NAME+"-"+tag)
    package=dest/(NAME+".zip")
    if not args.verify:
        dest.mkdir(parents=True,exist_ok=False)
        with zipfile.ZipFile(package,"x") as z:
            for name,data in files.items():
                z.writestr(zipfile.ZipInfo(name),data,compress_type=zipfile.ZIP_DEFLATED)
    verify(package,files,extract=not args.verify)


if __name__ == "__main__":
    main()
