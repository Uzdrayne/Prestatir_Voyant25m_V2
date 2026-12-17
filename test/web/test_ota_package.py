import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch
from types import SimpleNamespace

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "Prestatir_Network" / "tools"))
from ota_keys import init_key, load_key, load_public_key, private_path
from ota_format import package
from platformio_ota import configure


class BuildTests(unittest.TestCase):
    @patch.dict("os.environ", {"PRESTATIR_OTA_PACKAGE": "0"})
    def test_override_disables_private_key_and_export(self):
        with tempfile.TemporaryDirectory() as folder:
            env = Mock()
            env.subst.side_effect = {"$PROJECT_DIR": folder, "$BUILD_DIR": folder,
                                     "$PIOENV": "c3"}.__getitem__
            env.GetProjectOption.side_effect = {"custom_ota_product": "sensor",
                                                "custom_version": "1.0.0",
                                                "custom_ota_package": "1"}.get
            with patch("platformio_ota.load_public_key", return_value=ec.generate_private_key(
                    ec.SECP256R1()).public_key()) as public, patch("platformio_ota.load_key") as private:
                configure(env)
            public.assert_called_once_with(Path(folder))
            private.assert_not_called()
            env.AddPostAction.assert_not_called()
            self.assertTrue((Path(folder) / "OtaBuild.h").is_file())

    @patch.dict("os.environ", {"PRESTATIR_OTA_PACKAGE": "1"})
    def test_export_requires_current_image_and_uses_product_identity(self):
        with tempfile.TemporaryDirectory() as folder:
            env = Mock()
            env.subst.side_effect = {"$PROJECT_DIR": folder, "$BUILD_DIR": folder,
                                     "$PIOENV": "c3"}.__getitem__
            env.GetProjectOption.side_effect = {"custom_ota_product": "sensor", "custom_version": "1.0.0"}.get
            key = ec.generate_private_key(ec.SECP256R1())
            with patch("platformio_ota.load_public_key", return_value=key.public_key()), \
                    patch("platformio_ota.load_key", return_value=key) as private:
                private.return_value = ec.generate_private_key(ec.SECP256R1())
                with self.assertRaisesRegex(ValueError, "does not match"):
                    configure(env)
                private.assert_called_once_with(Path(folder), "sensor")
                env.AddPostAction.assert_not_called()
                private.return_value = key
                configure(env)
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

    @patch.dict("os.environ", {"PRESTATIR_OTA_KEY_PASSWORD": "test-only-passphrase"})
    def test_product_key_is_encrypted_isolated_and_never_replaced(self):
        with tempfile.TemporaryDirectory() as directory, \
                patch.object(Path, "home", return_value=Path(directory)), \
                patch("ota_keys.getpass.getpass", return_value="test-only-passphrase"):
            root = Path(directory) / "project"
            init_key(root, "sensor")
            public = load_public_key(root)
            self.assertEqual(load_key(root, "sensor").public_key().public_numbers(),
                             public.public_numbers())
            with self.assertRaises(FileExistsError):
                init_key(root, "sensor")
            with self.assertRaises(FileNotFoundError):
                load_key(root, "other")
            with patch.dict("os.environ", {"PRESTATIR_OTA_KEY_PASSWORD": "wrong"}):
                with self.assertRaises(ValueError):
                    load_key(root, "sensor")
            legacy = root / "tools" / "ota-signing-key.pem"
            legacy.parent.mkdir()
            private_path("sensor").rename(legacy)
            self.assertEqual(load_key(root, "sensor").public_key().public_numbers(),
                             public.public_numbers())


if __name__ == "__main__":
    unittest.main()
