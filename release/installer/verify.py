"""Verify the two local Windows downloads without running either executable."""
import hashlib
import lzma
from pathlib import Path
import sys
import zipfile

from build import CREDIT, HERE, MANUAL, digest, package, check


def verify(folder):
    downloads = folder/"Downloads"
    setup = downloads/"Install SuzEQ.exe"
    manual = downloads/MANUAL
    expected = "".join(f"{digest(p.read_bytes()).lower()}  {p.name}\n" for p in (setup,manual))
    check((downloads/"SHA256.txt").read_text(encoding="ascii")==expected, "Checksum mismatch")
    with zipfile.ZipFile(manual) as z:
        check(z.testzip() is None and len(z.namelist())==len(set(z.namelist())), "Invalid manual ZIP")
        files = {n:z.read(n) for n in z.namelist()}
    bundle = package.contents()
    check(set(files)==set(bundle)|{"README.md","RELEASE.md","LICENSE","Notices.txt","NOTICE.md"},
          "Unexpected download layout")
    for name,value in bundle.items():
        check(files[name]==value, "Bundle, documentation or licence mismatch")
    for name in ("README.md","RELEASE.md","NOTICE.md","LICENSE"):
        source = HERE/name
        if not source.exists():
            source = package.ROOT/name
        check(files[name]==source.read_bytes(), "Mismatched " + name)
    for name in ("README.md","RELEASE.md","NOTICE.md","Notices.txt"):
        check(files[name].decode("utf-8-sig").splitlines().count(CREDIT)==1, "Copyright mismatch")
    notices=files["Notices.txt"]
    check(notices==(folder/"Notices.txt").read_bytes() and files["LICENSE"] in notices and
          notices.endswith(files["Third-party notices.txt"]), "Missing notice")
    worker=(folder/"SuzEQFiles.exe").read_bytes()
    guard=(folder/"SuzEQGuard.exe").read_bytes()
    binary,meta=(files["SuzEQ.vst3/"+path] for path in (package.MODULE,package.INFO))
    hashes=" ".join(digest(part) for part in (binary,meta,guard,notices))
    check((folder/"SetupHashes.txt").read_text(encoding="ascii").strip()==hashes,"Wrong setup record")
    for part in (binary,meta):
        check(worker.count(part)==1 and digest(part).encode("utf-16le") in worker,"Unexpected resource")
    raw=setup.read_bytes()
    check(CREDIT.encode("utf-16le") in raw,"Wrong setup copyright")
    # Inno Setup 7.1.1 uses a solid LZMA2 block and filters x86 branch offsets
    # per executable in 64 KiB chunks. Check the exact stored data in memory.
    decoder=lzma.LZMADecompressor(lzma.FORMAT_RAW,filters=[dict(id=lzma.FILTER_LZMA2,dict_size=1<<23)])
    size=len(worker)+len(guard)+len(notices)
    data=decoder.decompress(raw[raw.index(b"zlb\x1a")+5:],max_length=size+1)
    check(decoder.eof and len(data)==size and data.endswith(notices),"Unexpected installer payload")
    for exe in (worker,guard):
        part=bytearray(data[:len(exe)])
        data=data[len(exe):]
        for start in range(0,len(part),65536):
            i=start
            stop=min(start+65536,len(part))-4
            while i<stop:
                if part[i] not in (0xE8,0xE9):
                    i+=1
                    continue
                if part[i+4] in (0,255):
                    addr=(int.from_bytes(part[i+1:i+4],"little")-(i+5)) & 0xFFFFFF
                    if addr & 0x800000:
                        part[i+4]^=255
                    part[i+1:i+4]=addr.to_bytes(3,"little")
                i+=5
        check(part==exe,"Inno payload differs from the original helper")
    print("PASS installer and ZIP, both helpers, plug-in, metadata, guide, licences and SHA-256")
    print("VST3",hashlib.sha256(binary).hexdigest())


if __name__=="__main__":
    verify(Path(sys.argv[1]).resolve())
