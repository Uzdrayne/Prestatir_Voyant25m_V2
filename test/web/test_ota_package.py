import hashlib
from pathlib import Path
import sys
import unittest

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from ota_package import package


class OtaPackageTests(unittest.TestCase):
    def setUp(self):
        self.key = ec.generate_private_key(ec.SECP256R1())
        self.image = b"\xe9" + bytes(range(256)) * 8
        self.data = package(self.key, "esp32-c3-clock-trial", "0.1.0", "20261215T142531Z", self.image)

    def test_layout_as_read_by_browser_and_device(self):
        self.assertEqual(self.data[:8], b"PTOTA001")
        self.assertEqual(self.data[8:40].rstrip(b"\0"), b"esp32-c3-clock-trial")
        self.assertEqual(self.data[40:56].rstrip(b"\0"), b"0.1.0")
        self.assertEqual(self.data[56:72], b"20261215T142531Z")
        self.assertEqual(int.from_bytes(self.data[72:76], "little"), len(self.image))
        self.assertEqual(self.data[76:108], hashlib.sha256(self.image).digest())
        self.assertEqual(self.data[180:], self.image)
        end = 110 + self.data[109]
        self.assertEqual(self.data[end:180], bytes(180 - end))
        self.key.public_key().verify(self.data[108:end], self.data[:108], ec.ECDSA(hashes.SHA256()))

    def test_signature_binds_profile_build_length_and_digest(self):
        for offset in (8, 40, 56, 72, 76):
            with self.subTest(offset=offset):
                changed = bytearray(self.data[:108])
                changed[offset] ^= 1
                with self.assertRaises(InvalidSignature):
                    self.key.public_key().verify(self.data[108:110 + self.data[109]], bytes(changed),
                                                 ec.ECDSA(hashes.SHA256()))

    def test_no_silent_field_truncation(self):
        with self.assertRaises(ValueError):
            package(self.key, "c" * 32, "0.1.0", "20261215T142531Z", self.image)
        with self.assertRaises(ValueError):
            package(self.key, "esp32", "0.1", "20261215T142531Z", self.image)


if __name__ == "__main__":
    unittest.main()
