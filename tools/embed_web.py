#!/usr/bin/env python3
"""Generate embedded web assets without external dependencies."""

import argparse
import gzip
import hashlib
from pathlib import Path
import re


CONTENT_TYPES = {
    ".html": "text/html; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".js": "application/javascript; charset=utf-8",
    ".json": "application/json; charset=utf-8",
    ".svg": "image/svg+xml",
    ".png": "image/png",
    ".jpg": "image/jpeg",
    ".jpeg": "image/jpeg",
    ".ico": "image/x-icon",
    ".woff": "font/woff",
    ".woff2": "font/woff2",
}
EXCLUDED_DIRECTORIES = {"new_web_migration"}
SAFE_PATH = re.compile(r"^[A-Za-z0-9._/-]+$")
REFERENCES = {
    ".css": re.compile(rb"""url\(["']?(/[A-Za-z0-9._/-]+\.woff2?)(?=["']?\))"""),
    ".html": re.compile(rb"""(?:src|href)=["'](/[A-Za-z0-9._/-]+\.(?:css|js))(?=["'])"""),
}


def versioned_path(url: str, data: bytes) -> str:
    return "/_v/" + hashlib.sha256(data).hexdigest()[:32] + url


def version_references(assets: dict) -> None:
    # Fonts change the CSS digest, which in turn changes the HTML validator.
    def replace(match):
        url = match[1].decode("ascii")
        if url not in assets:
            raise ValueError(f"Missing web asset: {url}")
        return match[0].replace(match[1], versioned_path(url, assets[url]).encode("ascii"))

    for suffix, pattern in REFERENCES.items():
        for url, data in assets.items():
            if url.endswith(suffix):
                assets[url] = pattern.sub(replace, data)


def declare(name: str, data: bytes) -> str:
    lines = [
        "    " + ", ".join(f"0x{byte:02x}" for byte in data[start:start + 16]) + ","
        for start in range(0, len(data), 16)
    ] or ["    0x00,"]
    return f"static const uint8_t {name}[] PROGMEM = {{\n" + "\n".join(lines) + "\n};"


def generate(web_dir: Path, output: Path) -> None:
    if not web_dir.is_dir():
        raise FileNotFoundError(f"Web directory not found: {web_dir}")
    files = sorted(
        path for path in web_dir.rglob("*")
        if path.is_file()
        and not any(part.startswith(".") for part in path.relative_to(web_dir).parts)
        and path.relative_to(web_dir).parts[0] not in EXCLUDED_DIRECTORIES
    )
    if not any(path.relative_to(web_dir).as_posix() == "index.html" for path in files):
        raise ValueError("web/index.html is required")

    assets = {}
    for path in files:
        relative = path.relative_to(web_dir).as_posix()
        if not SAFE_PATH.fullmatch(relative) or path.suffix.lower() not in CONTENT_TYPES:
            raise ValueError(f"Unsupported web asset: {relative}")
        if path.is_symlink():
            raise ValueError(f"Web assets must not be symlinks: {relative}")
        assets["/" + relative] = path.read_bytes()
    version_references(assets)

    declarations = []
    entries = []
    for index, (url, data) in enumerate(assets.items()):
        suffix = Path(url).suffix.lower()
        declarations.append(declare(f"asset_{index}", data))
        variant = "nullptr, 0"
        if suffix in {".html", ".css", ".js", ".json", ".svg"}:
            compressed = gzip.compress(data, compresslevel=9, mtime=0)
            if len(compressed) < len(data):
                declarations.append(declare(f"gzip_{index}", compressed))
                variant = f"gzip_{index}, {len(compressed)}"
        digest = hashlib.sha256(data).hexdigest()[:32]
        alias = f'"{versioned_path(url, data)}"' if suffix in {".js", ".css", ".woff", ".woff2"} else "nullptr"
        entries.append(f'    {{"{url}", "{CONTENT_TYPES[suffix]}", asset_{index}, {len(data)}, '
                       f'{variant}, "W/\\"{digest}\\"", {alias}}},')

    source = (
        '#include "Web/EmbeddedAssets.h"\n'
        '#include <Arduino.h>\n\n'
        'namespace prestatir {\n'
        + "\n".join(declarations)
        + "\nconst EmbeddedAsset embeddedAssets[] = {\n"
        + "\n".join(entries)
        + "\n};\n"
        + "const size_t embeddedAssetCount = sizeof(embeddedAssets) / sizeof(embeddedAssets[0]);\n"
        + "} // namespace prestatir\n"
    )
    output.parent.mkdir(parents=True, exist_ok=True)
    if not output.exists() or output.read_text(encoding="utf-8") != source:
        with output.open("w", encoding="utf-8", newline="\n") as generated_file:
            generated_file.write(source)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("web_dir", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    generate(args.web_dir, args.output)
