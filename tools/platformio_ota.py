"""Embed the build identity and export a signed browser-installable image."""

from datetime import datetime, timezone
from pathlib import Path
import sys

Import("env")
env = globals()["env"]
root = Path(env.subst("$PROJECT_DIR"))
build = Path(env.subst("$BUILD_DIR"))
sys.path.insert(0, str(root / "tools"))
from ota_package import load_key, manifest, package, serialization

profile = env.subst("$PIOENV")
version = env.GetProjectOption("custom_version")
stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
manifest(profile, version, stamp, b"")
key = load_key()
public = key.public_key().public_bytes(serialization.Encoding.DER,
                                       serialization.PublicFormat.SubjectPublicKeyInfo)
build.mkdir(parents=True, exist_ok=True)
(build / "OtaBuild.h").write_text(
    '#pragma once\n'
    f'static constexpr char otaProfile[] = "{profile}";\n'
    f'static constexpr char otaVersion[] = "{version}";\n'
    f'static constexpr char otaStamp[] = "{stamp}";\n'
    'static constexpr unsigned char otaPublicKey[] = {' + ','.join(map(str, public)) + '};\n',
    encoding="ascii")
env.Append(CPPPATH=[str(build)])


def export_ota(source, target, env):
    image = Path(target[0].get_abspath()).read_bytes()
    signed = package(key, profile, version, stamp, image)
    folder = root / "firmware" / profile
    folder.mkdir(parents=True, exist_ok=True)
    output = folder / f"Prestatir-{profile}-v{version}-{stamp}.bin"
    with output.open("xb") as binary:
        binary.write(signed)
    print(f"OTA: {output}")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", export_ota)
