import base64
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch
from types import SimpleNamespace

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from ota_package import encrypt_existing_key, load_key, load_public_key, prompt_passphrase
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "Prestatir_Network" / "tools"))
from ota_format import package
from platformio_ota import configure


class BuildTests(unittest.TestCase):
    @patch.dict("os.environ", {"PRESTATIR_OTA_PACKAGE": "1"})
    def test_export_requires_current_image_and_uses_product_identity(self):
        with tempfile.TemporaryDirectory() as folder:
            env = Mock()
            env.subst.side_effect = {"$PROJECT_DIR": folder, "$BUILD_DIR": folder,
                                     "$PIOENV": "c3"}.__getitem__
            env.GetProjectOption.side_effect = {"custom_ota_product": "sensor", "custom_version": "1.0.0"}.get
            key = ec.generate_private_key(ec.SECP256R1())
            configure(env, key.public_key, lambda: key)
            export = env.AddPostAction.call_args.args[1]
            image = Path(folder) / "firmware.bin"
            target = [SimpleNamespace(get_abspath=lambda: str(image))]
            image.write_bytes(b"\xe9old")
            with self.assertRaisesRegex(ValueError, "timestamp"):
                export([], target, env)
            header = (Path(folder) / "OtaBuild.h").read_text()
            stamp = header.split('otaStamp[] = "')[1][:16]
            image.write_bytes(b"\xe9" + stamp.encode() + b"\0")
            export([], target, env)
            data = (Path(folder) / "firmware" / "c3" / f"Prestatir-sensor-c3-v1.0.0-{stamp}.bin").read_bytes()
            self.assertEqual(data[56:72], stamp.encode())
            self.assertEqual(data[108:140], b"sensor".ljust(32, b"\0"))
            self.assertEqual(data[212:], image.read_bytes())


class OtaPackageTests(unittest.TestCase):
    def setUp(self):
        self.key = ec.generate_private_key(ec.SECP256R1())
        self.image = b"\xe9" + bytes(range(256)) * 8
        self.data = package(self.key, "voyant25m-v2", "c3-test", "0.1.0", "20261215T142531Z", self.image)

    def test_layout_as_read_by_browser_and_device(self):
        self.assertEqual(self.data[:8], b"PTOTA002")
        self.assertEqual(self.data[8:40].rstrip(b"\0"), b"c3-test")
        self.assertEqual(self.data[40:56].rstrip(b"\0"), b"0.1.0")
        self.assertEqual(self.data[56:72], b"20261215T142531Z")
        self.assertEqual(int.from_bytes(self.data[72:76], "little"), len(self.image))
        self.assertEqual(self.data[76:108], hashlib.sha256(self.image).digest())
        self.assertEqual(self.data[108:140], b"voyant25m-v2".ljust(32, b"\0"))
        self.assertEqual(self.data[212:], self.image)
        end = 142 + self.data[141]
        self.assertEqual(self.data[end:212], bytes(212 - end))
        self.key.public_key().verify(self.data[140:end], self.data[:140], ec.ECDSA(hashes.SHA256()))

    def test_signature_binds_profile_build_length_and_digest(self):
        for offset in (7, 8, 40, 56, 72, 76, 108, 139):
            with self.subTest(offset=offset):
                changed = bytearray(self.data[:140])
                changed[offset] ^= 1
                with self.assertRaises(InvalidSignature):
                    self.key.public_key().verify(self.data[140:142 + self.data[141]], bytes(changed),
                                                 ec.ECDSA(hashes.SHA256()))

    def test_no_silent_field_truncation(self):
        with self.assertRaises(ValueError):
            package(self.key, "voyant", "c" * 32, "0.1.0", "20261215T142531Z", self.image)
        with self.assertRaises(ValueError):
            package(self.key, "voyant", "esp32", "0.1", "20261215T142531Z", self.image)
        for product in ("", "a" * 32, "two words", "voyant\0"):
            with self.assertRaisesRegex(ValueError, "Invalid OTA product"):
                package(self.key, product, "esp32", "0.1.0", "20261215T142531Z", self.image)

    def test_encrypted_repository_key_loads_with_environment_password(self):
        encrypted = self.key.private_bytes(
            serialization.Encoding.PEM,
            serialization.PrivateFormat.PKCS8,
            serialization.BestAvailableEncryption(b"test-only-passphrase"))
        with patch("ota_package.REPOSITORY_KEY") as repository_key, \
                patch("ota_package.KEY"), \
                patch.dict("os.environ", {"PRESTATIR_OTA_KEY_PASSWORD": "test-only-passphrase"}):
            repository_key.is_file.return_value = True
            repository_key.read_bytes.return_value = encrypted
            loaded = load_key()
        self.assertEqual(loaded.public_key().public_numbers(), self.key.public_key().public_numbers())

    def test_encrypted_repository_key_rejects_wrong_password(self):
        encrypted = self.key.private_bytes(
            serialization.Encoding.PEM,
            serialization.PrivateFormat.PKCS8,
            serialization.BestAvailableEncryption(b"test-only-passphrase"))
        with patch("ota_package.REPOSITORY_KEY") as repository_key, \
                patch("ota_package.KEY"), \
                patch.dict("os.environ", {"PRESTATIR_OTA_KEY_PASSWORD": "wrong-passphrase"}):
            repository_key.is_file.return_value = True
            repository_key.read_bytes.return_value = encrypted
            with self.assertRaises(ValueError):
                load_key()

    def test_public_key_loads_without_private_key(self):
        encoded = self.key.public_key().public_bytes(
            serialization.Encoding.DER,
            serialization.PublicFormat.SubjectPublicKeyInfo)
        with patch("ota_package.PUBLIC_KEY") as public_key:
            public_key.is_file.return_value = True
            public_key.read_bytes.return_value = encoded
            loaded = load_public_key()
        self.assertEqual(loaded.public_numbers(), self.key.public_key().public_numbers())

    def test_existing_key_is_encrypted_without_changing_its_identity(self):
        source = self.key.private_bytes(
            serialization.Encoding.PEM,
            serialization.PrivateFormat.PKCS8,
            serialization.NoEncryption())
        with tempfile.TemporaryDirectory() as directory:
            target = Path(directory) / "ota-signing-key.pem"
            with patch("ota_package.KEY") as local_key, \
                    patch("ota_package.REPOSITORY_KEY", target), \
                    patch("ota_package.prompt_passphrase",
                          side_effect=["test-only-passphrase-16", "test-only-passphrase-16"]):
                local_key.is_file.return_value = True
                local_key.read_bytes.return_value = source
                encrypt_existing_key()
            self.assertTrue(target.read_bytes().startswith(b"-----BEGIN ENCRYPTED PRIVATE KEY-----"))
            encrypted_key = serialization.load_pem_private_key(
                target.read_bytes(), password=b"test-only-passphrase-16")
            self.assertEqual(encrypted_key.public_key().public_numbers(),
                             self.key.public_key().public_numbers())

    def test_windows_prompt_returns_secret_without_echoing_it(self):
        phrase = "a-private-passphrase"
        result = SimpleNamespace(stdout=base64.b64encode(phrase.encode()).decode("ascii"))
        with patch("ota_package.os.name", "nt"), \
                patch("ota_package.subprocess.run", return_value=result) as run:
            self.assertEqual(prompt_passphrase("Passphrase"), phrase)
        self.assertNotIn(phrase, str(run.call_args))


if __name__ == "__main__":
    unittest.main()
