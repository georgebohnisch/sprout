"""Offline consistency checks for the native release and its local guides."""

import base64
import re
import unittest
from pathlib import Path
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]
README = ROOT / "README.md"
GUIDE = ROOT / "docs/sprout.md"


def prose(path):
    # Shell examples can contain comments that look like heading anchors.
    return re.sub(r"^```.*?^``` *$", "", path.read_text(encoding="utf-8"), flags=re.M | re.S)


class DocumentationTests(unittest.TestCase):
    def test_local_links(self):
        for page in [README, *sorted(GUIDE.parent.glob("*.md"))]:
            body = prose(page)
            links = re.findall(r"\]\(([^\s)]+)\)|<img src=\"([^\"]+)\"", body)
            for markdown, image in links:
                url = urlsplit(markdown or image)
                if url.scheme or url.netloc:
                    continue
                with self.subTest(page=page.name, link=url.geturl()):
                    target = page.parent / unquote(url.path) if url.path else page
                    self.assertTrue(target.exists(), target)
                    if url.fragment and target.suffix == ".md":
                        headings = re.findall(r"^#{1,6} (.+)$", prose(target), re.M)
                        anchors = {
                            re.sub(r"[^\w -]", "", h.lower()).replace(" ", "-") for h in headings
                        }
                        self.assertIn(unquote(url.fragment), anchors)

    def test_sprout_header(self):
        readme = README.read_text()
        self.assertIn('src="assets/sprout/readme.svg"', readme)
        self.assertNotRegex(readme, r"(?i)classic[ -]?mcp")
        # The README magnifies the Finder icon. Keep the same drawing at both sizes.
        svg = (ROOT / "assets/sprout/readme.svg").read_text()
        encoded = re.search(r'data:image/png;base64,([^"]+)', svg)[1]
        self.assertEqual(base64.b64decode(encoded, validate=True),
                         (ROOT / "assets/sprout/mark-32.png").read_bytes())

    def test_package_links(self):
        header = (ROOT / "native/classic/version.h").read_text()
        version = re.search(r'^#define CLASSIC_VERSION "([\d.]+)"$', header, re.M)[1]
        # The download always goes to a published release, even between
        # tags. The verification entry identifies the local build exactly.
        latest = "https://github.com/georgebohnisch/sprout/releases/latest"
        for page in (README, GUIDE):
            with self.subTest(page=page.name):
                self.assertRegex(prose(page), rf"(?m)^1\. Download .*\]\({re.escape(latest)}\)")
        self.assertRegex(prose(GUIDE), rf"`Sprout-{re.escape(version)}\.bin` is [\d,]+ bytes\. "
                         r"Its SHA-256 is `[0-9a-f]{64}`\.")

    def test_catalog_summary(self):
        # The guest SDK test also compares these names to live tools/list.
        readme = prose(README)
        catalog = re.findall(r"^\| `([a-z_]+)` \|", readme, re.M)
        self.assertEqual(len(catalog), len(set(catalog)))
        self.assertIn(f"**{len(catalog)} tools**", readme)
        self.assertIn(f"[{len(catalog)} native tools]", prose(GUIDE))
