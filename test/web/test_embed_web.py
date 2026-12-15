import gzip
import importlib.util
from pathlib import Path
import re
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[2] / "tools" / "embed_web.py"
spec = importlib.util.spec_from_file_location("embed_web", SCRIPT)
embed_web = importlib.util.module_from_spec(spec)
spec.loader.exec_module(embed_web)


class EmbedWebTests(unittest.TestCase):
    def test_font_change_invalidates_css_and_html_but_not_script(self):
        def render(font):
            assets = {
                "/index.html": b'<link href="/styles.css"><script src="/app.js"></script><a href="/game.html">',
                "/styles.css": b"src:url(/fonts/text.woff2)",
                "/fonts/text.woff2": font,
                "/app.js": b"hello",
            }
            embed_web.version_references(assets)
            return assets

        before, after = render(b"old"), render(b"new")
        self.assertNotEqual(before["/styles.css"], after["/styles.css"])
        self.assertNotEqual(before["/index.html"], after["/index.html"])
        self.assertEqual(before["/index.html"].split(b"<script")[1], after["/index.html"].split(b"<script")[1])
        self.assertIn(b'href="/game.html"', after["/index.html"])
        self.assertRegex(after["/index.html"], rb'src="/_v/[0-9a-f]{32}/app.js"')

    def test_missing_reference_fails_the_build(self):
        with self.assertRaisesRegex(ValueError, "Missing web asset: /lost.js"):
            embed_web.version_references({"/index.html": b'<script src="/lost.js">'})

    def test_assets_are_binary_safe_and_rebuilt_after_changes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            web = root / "web"
            web.mkdir()
            (web / "index.html").write_bytes(b"hello")
            (web / "image.png").write_bytes(b"\x00\xff")
            (web / ".gitkeep").touch()
            output = root / "build" / "assets.cpp"
            embed_web.generate(web, output)
            content = output.read_text(encoding="utf-8")
            self.assertIn('{"/image.png", "image/png", asset_0, 2, nullptr, 0,', content)
            self.assertIn("0x00, 0xff", content)
            self.assertIn('{"/index.html", "text/html; charset=utf-8", asset_1, 5, nullptr, 0,', content)
            (web / "image.png").unlink()
            (web / "index.html").write_bytes(b"new")
            embed_web.generate(web, output)
            content = output.read_text(encoding="utf-8")
            self.assertNotIn("/image.png", content)
            self.assertIn('{"/index.html", "text/html; charset=utf-8", asset_0, 3, nullptr, 0,', content)

    def test_gzip_round_trip_and_content_validator(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            web = root / "web"
            web.mkdir()
            page = web / "index.html"
            data = b"<p>Hello!</p>" * 100
            page.write_bytes(data)
            output = root / "assets.cpp"
            embed_web.generate(web, output)
            source = output.read_text(encoding="utf-8")
            block = source.split("gzip_0[] PROGMEM = {")[1].split("};")[0]
            compressed = bytes(int(x, 16) for x in re.findall(r"0x(..)", block))
            self.assertEqual(gzip.decompress(compressed), data)
            self.assertIn(f"gzip_0, {len(compressed)},", source)
            embed_web.generate(web, output)
            self.assertEqual(output.read_text(encoding="utf-8"), source)
            page.write_bytes(data.replace(b"!", b"?"))
            embed_web.generate(web, output)
            self.assertNotEqual(source.split("W/")[1], output.read_text(encoding="utf-8").split("W/")[1])

    def test_invalid_assets_fail_explicitly(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            with self.assertRaises(ValueError):
                embed_web.generate(root, root / "out" / "assets.cpp")
            (root / "index.html").write_text("ok", encoding="utf-8")
            (root / "unknown.bin").write_bytes(b"x")
            with self.assertRaisesRegex(ValueError, "Unsupported web asset"):
                embed_web.generate(root, root / "out" / "assets.cpp")

    def test_migration_directory_is_not_embedded(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            web = root / "web"
            migration = web / "new_web_migration"
            migration.mkdir(parents=True)
            (web / "index.html").write_text("ok", encoding="utf-8")
            (migration / "MIGRATION.md").write_text("notes", encoding="utf-8")
            (migration / "index.html").write_text("staged", encoding="utf-8")
            output = root / "out" / "assets.cpp"

            embed_web.generate(web, output)

            content = output.read_text(encoding="utf-8")
            self.assertNotIn("new_web_migration", content)
            self.assertNotIn("MIGRATION.md", content)
            self.assertIn('{"/index.html", "text/html; charset=utf-8", asset_0, 2,', content)


if __name__ == "__main__":
    unittest.main()
