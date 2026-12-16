"""Voyant OTA key management. The package format lives in Prestatir Network."""

import argparse
import base64
import getpass
import os
from pathlib import Path
import subprocess
import sys

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric import ec


KEY = Path.home() / ".prestatir" / "ota-signing.pem"
REPOSITORY_KEY = Path(__file__).with_name("ota-signing-key.pem")
PUBLIC_KEY = Path(__file__).with_name("ota-signing-public.der")
KEY_PASSWORD_ENV = "PRESTATIR_OTA_KEY_PASSWORD"


def prompt_passphrase(prompt):
    if os.name != "nt":
        return getpass.getpass(prompt)
    prompt_literal = prompt.replace("'", "''")
    command = (
        f"$secret = Read-Host -Prompt '{prompt_literal}' -AsSecureString; "
        "$ptr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secret); "
        "try { [Console]::Out.Write([Convert]::ToBase64String("
        "[Text.Encoding]::UTF8.GetBytes("
        "[Runtime.InteropServices.Marshal]::PtrToStringBSTR($ptr)))) } "
        "finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($ptr) }"
    )
    try:
        result = subprocess.run(
            ["powershell.exe", "-NoLogo", "-NoProfile", "-Command", command],
            check=True, capture_output=True, text=True)
    except (OSError, subprocess.CalledProcessError) as error:
        raise RuntimeError(
            f"Secure PowerShell prompt failed; set {KEY_PASSWORD_ENV} in the process environment") from error
    try:
        return base64.b64decode(result.stdout, validate=True).decode("utf-8")
    except (ValueError, UnicodeDecodeError) as error:
        raise RuntimeError("PowerShell returned invalid passphrase input") from error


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
    if REPOSITORY_KEY.is_file():
        password = os.environ.get(KEY_PASSWORD_ENV)
        if password is None:
            if not sys.stdin.isatty():
                raise RuntimeError(
                    f"Set {KEY_PASSWORD_ENV} for non-interactive builds")
            password = prompt_passphrase("OTA signing-key passphrase")
        key = serialization.load_pem_private_key(
            REPOSITORY_KEY.read_bytes(), password=password.encode("utf-8"))
    else:
        if not KEY.is_file():
            raise FileNotFoundError("Missing OTA key: restore ~/.prestatir/ota-signing.pem or run "
                                    "tools/ota_package.py --init-key for a NEW fleet only")
        key = serialization.load_pem_private_key(KEY.read_bytes(), password=None)
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        raise ValueError("Expected an ECDSA P-256 signing key")
    return key


def load_public_key():
    if not PUBLIC_KEY.is_file():
        raise FileNotFoundError(
            "Missing OTA public key: run tools/ota_package.py --export-public-key")
    key = serialization.load_der_public_key(PUBLIC_KEY.read_bytes())
    if not isinstance(key, ec.EllipticCurvePublicKey) or not isinstance(key.curve, ec.SECP256R1):
        raise ValueError("Expected an ECDSA P-256 OTA public key")
    return key


def export_public_key():
    if PUBLIC_KEY.exists():
        raise FileExistsError(f"Refusing to overwrite {PUBLIC_KEY}")
    key = load_key()
    public = key.public_key().public_bytes(
        serialization.Encoding.DER,
        serialization.PublicFormat.SubjectPublicKeyInfo)
    with PUBLIC_KEY.open("xb") as output:
        output.write(public)
    PUBLIC_KEY.chmod(0o644)
    print("OTA public key exported. It is safe to commit this file.")


def encrypt_existing_key():
    if not KEY.is_file():
        raise FileNotFoundError("The existing local OTA key was not found at ~/.prestatir/ota-signing.pem")
    if REPOSITORY_KEY.exists():
        raise FileExistsError(f"Refusing to overwrite {REPOSITORY_KEY}")

    password = prompt_passphrase("New repository-key passphrase (16+ characters)")
    if len(password) < 16:
        raise ValueError(f"Only {len(password)} characters were received; use at least 16")
    confirmation = prompt_passphrase("Confirm passphrase")
    if password != confirmation:
        raise ValueError("Passphrases do not match")

    key = serialization.load_pem_private_key(KEY.read_bytes(), password=None)
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        raise ValueError("Expected an ECDSA P-256 signing key")
    encrypted = key.private_bytes(
        serialization.Encoding.PEM,
        serialization.PrivateFormat.PKCS8,
        serialization.BestAvailableEncryption(password.encode("utf-8")))
    with REPOSITORY_KEY.open("xb") as output:
        output.write(encrypted)
    REPOSITORY_KEY.chmod(0o600)
    print("Encrypted OTA key created. Commit this encrypted key and the public key; keep the passphrase outside Git.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_mutually_exclusive_group(required=True)
    actions.add_argument("--init-key", action="store_true",
                         help="create a NEW key for a new fleet only")
    actions.add_argument("--encrypt-existing-key", action="store_true",
                         help="encrypt the existing local key into the repository")
    actions.add_argument("--export-public-key", action="store_true",
                         help="export the public key for builds without OTA signing")
    options = parser.parse_args()
    if options.init_key:
        create_key()
    elif options.encrypt_existing_key:
        encrypt_existing_key()
    else:
        export_public_key()
