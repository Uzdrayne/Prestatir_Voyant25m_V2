"""Generate web assets before PlatformIO compiles the firmware."""

from pathlib import Path
import sys

Import("env")  # type: ignore[name-defined]
env = globals()["env"]

project_dir = Path(env.subst("$PROJECT_DIR"))
build_dir = Path(env.subst("$BUILD_DIR"))
sys.path.insert(0, str(project_dir / "tools"))
from embed_web import generate

generated_dir = build_dir / "web-generated-src"
generate(project_dir / "web", generated_dir / "web_assets.cpp")
env.Append(CPPPATH=[str(project_dir / "src")])
env.BuildSources(str(build_dir / "web-generated-obj"), str(generated_dir))
