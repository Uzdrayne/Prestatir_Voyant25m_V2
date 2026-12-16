"""Supply the voyant key providers to the shared OTA builder."""

from pathlib import Path
import sys

Import("env")
env = globals()["env"]
root = Path(env.subst("$PROJECT_DIR"))
sys.path.insert(0, str(root / "tools"))
from ota_package import load_key, load_public_key

sys.path.insert(0, str(root.parent / "Prestatir_Network" / "tools"))
from platformio_ota import configure

configure(env, load_public_key, load_key)
