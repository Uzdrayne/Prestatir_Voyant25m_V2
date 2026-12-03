import importlib.util
from pathlib import Path
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[2] / "tools" / "embed_web.py"
spec = importlib.util.spec_from_file_location("embed_web", SCRIPT)
embed_web = importlib.util.module_from_spec(spec)
spec.loader.exec_module(embed_web)


class EmbedWebTests(unittest.TestCase):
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
            self.assertIn('{"/image.png", "image/png", asset_0, 2}', content)
            self.assertIn("0x00, 0xff", content)
            self.assertIn('{"/index.html", "text/html; charset=utf-8", asset_1, 5}', content)
            (web / "image.png").unlink()
            (web / "index.html").write_bytes(b"new")
            embed_web.generate(web, output)
            content = output.read_text(encoding="utf-8")
            self.assertNotIn("/image.png", content)
            self.assertIn('{"/index.html", "text/html; charset=utf-8", asset_0, 3}', content)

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
            self.assertIn('{"/index.html", "text/html; charset=utf-8", asset_0, 2}', content)


if __name__ == "__main__":
    unittest.main()
