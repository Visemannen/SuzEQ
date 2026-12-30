"""Build the two Windows x64 downloads without installing the plug-in."""
from pathlib import Path
import argparse
import hashlib
import os
import re
import struct
import subprocess as sp
import sys
import zipfile
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "release"))
import package
import privacy

CREDIT = "Copyright © 2026 Shaun Wiseman"
OWNER = CREDIT.split(" ", 3)[-1]
VERSION = "2.0.0"
NUMERIC = VERSION + ".0"
MANUAL = "SuzEQ-2.0-Windows-x64-manual.zip"
CSC = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319/csc.exe"


def digest(data):
    return hashlib.sha256(data).hexdigest().upper()


def check(ok, error):
    if not ok:
        raise ValueError(error)


def compile_helper(folder, source, guard):
    exe = folder / ("SuzEQGuard.exe" if guard else "SuzEQFiles.exe")
    options = ["/define:REMOVE"] if guard else ["/resource:binary.bin,binary", "/resource:metadata.bin,metadata"]
    sp.run([CSC, "/nologo", "/target:winexe", "/platform:x64", "/optimize+", "/debug-",
            "/win32manifest:setup.manifest", "/out:"+exe.name, *options, source, "Package.cs"],
           cwd=folder, check=True)
    return exe


def logo():
    # The Wiseman mark from the product page, rendered at five pixels per unit.
    def chunk(name, data):
        return struct.pack(">I", len(data))+name+data+struct.pack(">I", zlib.crc32(name+data))
    def ink(x, y):
        dx = abs(abs(x-21)-10)
        return (7.7 <= (dx*dx+(y-12)**2)**.5 <= 10.3 or
                (dx <= 2 and abs(y-12) <= 1.3) or (2 <= x <= 40 and abs(y-28) <= 1.3))
    rows = bytearray()
    for y in range(240):
        rows.append(0)
        for x in range(240):
            rows.extend((255, 171, 106) if ink((x-15)/5, (y-40)/5) else (41, 32, 25))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B",240,240,8,2,0,0,0)) +
            chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def validate_compiler(iscc):
    check(iscc.is_file(), "Set ISCC to the Inno Setup 7 compiler.")
    command = """
$ErrorActionPreference='Stop'
foreach ($name in 'ISCC.exe','ISCmplr.dll','ISPP.dll') {
    $sign=Get-AuthenticodeSignature -LiteralPath (Join-Path $env:INNO_DIR $name)
    if ($sign.Status -ne 'Valid' -or $sign.SignerCertificate.GetNameInfo('SimpleName',$false) -ne 'Pyrsys B.V.') {
        throw "Unverified Inno Setup component $name"
    }
}
"""
    check(iscc.name.lower()=="iscc.exe", "Unexpected compiler name")
    sp.run(["powershell.exe","-NoProfile","-NonInteractive","-Command",command],
           env=dict({k:v for k,v in os.environ.items() if k.upper()!="PSMODULEPATH"}, INNO_DIR=str(iscc.parent)),check=True)


def previous_setups(known):
    pairs = {tuple(row.split()[:2]) for row in known}
    entries = (HERE/"KnownSetups.txt").read_text(encoding="ascii").splitlines()
    check(len(entries)==len(set(entries)), "Duplicate previous installer")
    rules = []
    for row in entries:
        check(re.fullmatch(r"[A-F0-9]{64}( [A-F0-9]{64}){3}",row), "Invalid installer fingerprint")
        binary, metadata, guard, notices = row.split()
        check((binary,metadata) in pairs, "Installer refers to an unknown bundle")
        rules.append(f"      if (Identity = 'B{binary}{metadata}') and "
                     f"(CompareText(ToolHash, '{guard}') = 0) and "
                     f"(CompareText(NoticeHash, '{notices}') = 0) then Result := True;")
    return "\n".join(rules) + "\n"


def build(folder, bundle, iscc):
    validate_compiler(iscc)
    package.BUNDLE = bundle
    files = package.contents()
    paths = {f.relative_to(bundle).as_posix() for f in bundle.rglob("*")}
    check(paths=={"Contents","Contents/Resources","Contents/x86_64-win",package.MODULE,package.INFO},
          "Expected only the complete Windows VST3 bundle.")
    for path in [bundle, *bundle.rglob("*")]:
        check(not path.is_symlink() and not path.is_junction(),"Unexpected redirected bundle path")
    core = files["SuzEQ.vst3/"+package.MODULE]
    meta = files["SuzEQ.vst3/"+package.INFO]
    # package.contents() validates both the About and Windows copyright fields.
    for data in (meta,files["User Guide.html"]):
        check(all(OWNER.encode(enc) not in data for enc in ("utf8","utf-16le")), "Unexpected product credit")
    for name in ("README.md","RELEASE.md","LICENSE"):
        if name not in files:
            files[name] = (HERE/name).read_bytes()
        if name!="LICENSE":
            privacy.check(name,files[name])
            check(files[name].decode("utf8").splitlines().count(CREDIT)==1, "Wrong documentation credit")
    if "NOTICE.md" not in files:
        files["NOTICE.md"] = (HERE/"NOTICE.md").read_bytes()
    check(files["NOTICE.md"].decode("utf8").splitlines().count(CREDIT)==1, "Wrong source notice credit")
    text = (HERE/"Terms.txt").read_text(encoding="utf-8")
    check(text.splitlines().count(CREDIT)==1 and text.count(CREDIT)==1,"Unexpected credit in terms")
    privacy.check("Terms", text.encode())
    notices = (text.rstrip().replace("\n","\r\n")+"\r\n\r\n").encode("utf-8-sig")
    notices += files["LICENSE"]+b"\r\n\r\n"+files["Third-party notices.txt"]
    check(notices.decode("utf-8-sig").count(OWNER)==1,"Unexpected notice attribution")
    files["Notices.txt"] = notices
    folder.mkdir(parents=True,exist_ok=False)
    downloads = folder/"Downloads"
    downloads.mkdir()
    (folder/"Notices.txt").write_bytes(notices)
    (folder/"SuzEQ.png").write_bytes(logo())
    (folder/"binary.bin").write_bytes(core)
    (folder/"metadata.bin").write_bytes(meta)
    known = (HERE/"Known.txt").read_text().splitlines()
    check(len(known)==len(set(known)) and all(re.fullmatch(r"[A-F0-9]{64} [A-F0-9]{64} (1\.[01]|2\.0)\.0",row)
                                              for row in known), "Invalid release fingerprint")
    (folder/"Previous.iss").write_bytes(previous_setups(known).encode("ascii"))
    declarations = "\n".join('        "'+row+'",' for row in known)
    (folder/"Package.cs").write_text(f'''using System.Reflection;
[assembly: AssemblyCopyright("{CREDIT}")]
[assembly: AssemblyVersion("{NUMERIC}")]
[assembly: AssemblyFileVersion("{NUMERIC}")]
[assembly: AssemblyInformationalVersion("{VERSION}")]
internal static class Package {{
    internal const string Number = "{VERSION}";
    internal const string Binary = "{digest(core)}";
    internal const string Metadata = "{digest(meta)}";
    internal static readonly string[] Known = {{
{declarations}
    }};
}}
''',encoding="utf-8-sig")
    template=(HERE/"setup.manifest").read_text()
    (folder/"setup.manifest").write_text(template.replace("@NUMERIC@",NUMERIC).replace("@VERSION@",VERSION))
    worker=compile_helper(folder, HERE/"Setup.cs",False)
    guard=compile_helper(folder, HERE/"Setup.cs",True)
    for p in (worker,guard):
        privacy.check(p.name, p.read_bytes(),binary=True)
    definitions = dict(SetupCopyright=CREDIT,SuzEQVersion=VERSION,FileVersion=NUMERIC,
                       GuardHash=digest(guard.read_bytes()),NoticesHash=digest(notices))
    (folder/"Version.iss").write_text("".join(f'#define {k} "{v}"\n' for k,v in definitions.items()),
                                      encoding="utf-8-sig")
    sp.run([iscc,"/Q","/DBuildRoot="+str(folder),HERE/"SuzEQ.iss"],check=True)
    with zipfile.ZipFile(downloads/MANUAL,"x",zipfile.ZIP_DEFLATED) as z:
        for name,data in sorted(files.items()):
            z.writestr(name,data)
    with zipfile.ZipFile(downloads/MANUAL) as z:
        check(z.testzip() is None and sorted(z.namelist())==sorted(files) and
              all(z.read(n)==data for n,data in files.items()),"Manual package mismatch")
    outputs = [downloads/"Install SuzEQ.exe", downloads/MANUAL]
    (downloads/"SHA256.txt").write_bytes("".join(
        f"{digest(p.read_bytes()).lower()}  {p.name}\n" for p in outputs).encode("ascii"))
    # Keep this record with the build, outside the two downloads.
    (folder/"SetupHashes.txt").write_bytes(
        f"{digest(core)} {digest(meta)} {definitions['GuardHash']} {digest(notices)}\n".encode("ascii"))
    print("SuzEQ",VERSION,digest(core),digest(meta))


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",type=Path)
    parser.add_argument("--bundle",type=Path,default=package.BUNDLE)
    parser.add_argument("--iscc",type=Path,default=os.environ.get("ISCC",r"C:\Program Files\Inno Setup 7\ISCC.exe"))
    args=parser.parse_args()
    build(args.output.resolve(),args.bundle.resolve(),args.iscc.resolve())
