"""Exercise the release checks without touching an existing archive or build."""
import contextlib
from importlib.util import module_from_spec, spec_from_file_location
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
import zipfile
from run import ROOT, OUT

spec=spec_from_file_location("local_package",ROOT/"release/package.py")
package=module_from_spec(spec)
spec.loader.exec_module(package)


class PackageTests(unittest.TestCase):
    def setUp(self):
        OUT.mkdir(exist_ok=True)
        tmp=TemporaryDirectory(dir=OUT)
        self.addCleanup(tmp.cleanup)
        self.dest=Path(tmp.name)
        self.archive=self.dest/"test.zip"
        self.files={"SuzEQ.vst3/"+package.MODULE:b"module",
                    "SuzEQ.vst3/"+package.INFO:b"info","Read me.txt":b"guide","User Guide.html":b"manual",
                    "Third-party notices.txt":b"notices"}
        self.write(self.files)

    def write(self, files):
        with zipfile.ZipFile(self.archive,"w") as z:
            for name,data in files.items():
                z.writestr(name,data)

    def verify(self,extract=False):
        with contextlib.redirect_stdout(StringIO()):
            package.verify(self.archive,self.files,extract)

    def test_offline_manual(self):
        guide = package.offline_guide().decode("utf-8")
        self.assertIn("Mid/Side basics", guide)
        self.assertIn("What Solo plays", guide)
        self.assertEqual(guide.count("data:image/png;base64,"), 4)
        self.assertIn("VST® Compatible", guide)
        self.assertIn("VST is a registered trademark of Steinberg Media Technologies GmbH.", guide)
        self.assertIn("Read AGPLv3", guide)
        self.assertEqual(guide.count("<article "), 42)
        self.assertEqual(guide.count("</article>"), 42)
        self.assertEqual(guide.count("<li>"), 143)
        self.assertNotIn("<script", guide.lower())
        self.assertNotIn("https://", guide.lower())
        self.assertNotIn("file://", guide.lower())
        self.assertNotIn("**", guide)

    def test_missing_and_unexpected_files(self):
        for original in self.files:
            self.write({name:data for name,data in self.files.items() if name!=original})
            with self.assertRaisesRegex(ValueError,"invalid archive"):
                self.verify(True)
        self.write({**self.files,"Extra.txt":b"unexpected"})
        with self.assertRaisesRegex(ValueError,"invalid archive"):
            self.verify(True)
        self.assertFalse((self.dest/"unpacked").exists())

    def test_mismatch_and_unpacked_changes(self):
        self.verify(True)
        self.verify()
        for name,data in self.files.items():
            path=self.dest/"unpacked"/name
            path.write_bytes(data+b"!")
            with self.assertRaisesRegex(ValueError,"extracted file mismatch"):
                self.verify()
            path.write_bytes(data)
        (self.dest/"SHA256.txt").write_text("wrong")
        with self.assertRaisesRegex(ValueError,"checksum mismatch"):
            self.verify()
        self.write({**self.files,"Read me.txt":b"other guide"})
        with self.assertRaisesRegex(ValueError,"archive content mismatch"):
            self.verify()

    def test_unexpected_unpacked_file(self):
        self.verify(True)
        (self.dest/"unpacked"/"other.txt").write_text("unexpected")
        with self.assertRaisesRegex(ValueError,"unexpected unpacked content"):
            self.verify()
