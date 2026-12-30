"""Exercise disclosure checks with synthetic input only."""
from pathlib import Path
import runpy
import unittest

privacy = runpy.run_path(str(Path(__file__).resolve().parents[1]/"release/privacy.py"))


class PrivacyTests(unittest.TestCase):
    def test_public_inputs(self):
        privacy["sources"]()
        privacy["check"]("invite", privacy["CONTACT"].encode())

    def test_embedded_notices(self):
        notices = (privacy["ROOT"]/"release/Third-party notices.txt").read_bytes()
        privacy["check"]("module", notices, binary=True)
        with self.assertRaises(ValueError):
            privacy["check"]("module", notices + b"\0sample" + b"@example.invalid", binary=True)

    def test_unapproved_data(self):
        for text in ("example" + "@example.invalid", "C:" + "/Users/" + "sample/project",
                     "file:" + "///example", "https:" + "//example.invalid"):
            with self.assertRaises(ValueError):
                privacy["check"]("sample", text.encode())
            if not text.startswith("https"):
                for encoding in ("utf-8", "utf-16le"):
                    with self.assertRaises(ValueError):
                        privacy["check"]("sample", text.encode(encoding), binary=True)
