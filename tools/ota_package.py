"""Prestatir OTA package: signed fixed-size manifest, followed by the ESP application."""

import argparse
import hashlib
from pathlib import Path
import re
import struct

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec


KEY = Path.home() / ".prestatir" / "ota-signing.pem"
MANIFEST = struct.Struct("<8s32s16s16sI32s")
SIGNATURE_SIZE = 72


def create_key():
    KEY.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    private = ec.generate_private_key(ec.SECP256R1())
    with KEY.open("xb") as output:
        output.write(private.private_bytes(serialization.Encoding.PEM,
                                           serialization.PrivateFormat.PKCS8,
                                           serialization.NoEncryption()))
    KEY.chmod(0o600)
    print("OTA signing key created outside the repository. Keep a secure backup.")


def load_key():
    if not KEY.is_file():
        raise FileNotFoundError("Missing OTA key: restore ~/.prestatir/ota-signing.pem or run "
                                "tools/ota_package.py --init-key for a NEW fleet only")
    key = serialization.load_pem_private_key(KEY.read_bytes(), password=None)
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        raise ValueError("Expected an ECDSA P-256 signing key")
    return key


def manifest(profile, version, stamp, image):
    if not re.fullmatch(r"[A-Za-z0-9_-]{1,31}", profile):
        raise ValueError("Invalid OTA profile")
    if len(version) > 15 or not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Expected a MAJOR.MINOR.PATCH version (max 15 characters)")
    if not re.fullmatch(r"[0-9]{8}T[0-9]{6}Z", stamp):
        raise ValueError("Expected a UTC build timestamp")
    return MANIFEST.pack(b"PTOTA001", profile.encode(), version.encode(), stamp.encode(),
                         len(image), hashlib.sha256(image).digest())


def package(key, profile, version, stamp, image):
    if not image.startswith(b"\xe9"):
        raise ValueError("Not an ESP application image")
    header = manifest(profile, version, stamp, image)
    signature = key.sign(header, ec.ECDSA(hashes.SHA256()))
    key.public_key().verify(signature, header, ec.ECDSA(hashes.SHA256()))
    return header + signature.ljust(SIGNATURE_SIZE, b"\0") + image


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--init-key", action="store_true", required=True)
    parser.parse_args()
    create_key()
