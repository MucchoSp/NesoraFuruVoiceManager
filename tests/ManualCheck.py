"""Check the website draft separately from the documents shipped in ZIPs."""
from html.parser import HTMLParser
import json
from pathlib import Path
import re
import sys
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
MANUAL = ROOT / "doc/manual"


def require(ok, message):
    if not ok:
        raise ValueError(message)


class Guide(HTMLParser):
    def __init__(self):
        super().__init__()
        self.ids = set()
        self.links = set()
        self.sections = set()
        self.styles = []

    def handle_starttag(self, tag, attrs):
        attr = dict(attrs)
        if "id" in attr:
            key = attr["id"]
            require(key and key not in self.ids, f"Duplicate or empty id: {key}")
            self.ids.add(key)
        if tag == "section":
            self.sections.add(attr.get("id"))
        if tag == "a":
            href = attr.get("href", "")
            require(href.startswith("#"), f"Expected an in-page link: {href}")
            self.links.add(href[1:])
        if tag == "link":
            self.styles.append(attr.get("href"))
        require(tag not in ("base", "script", "iframe") and "src" not in attr,
                f"Unexpected dependency in {tag}")


def check_source(readme):
    html = (MANUAL / "getting-started.html").read_text(encoding="utf-8")
    for text in (readme.decode("utf-8"), html):
        require(not re.search(r"\bdocs[/\\]", text), "Reference to unshipped docs/")
    page = Guide()
    page.feed(html)
    page.close()
    require(page.styles == ["manual.css"], "Expected the local manual.css stylesheet")
    require(not (page.links - page.ids), f"Broken links: {page.links - page.ids}")
    require(page.sections and page.sections <= page.links, "Unlinked section in guide")
    css = (MANUAL / "manual.css").read_text(encoding="utf-8")
    require(css.strip() and not re.search(r"@import|url\s*\(", css, re.I), "Check CSS dependencies")


def check_zip(path, prefix, readme):
    with ZipFile(path) as archive:
        record = json.loads(archive.read(prefix + "packages/manager.json"))
        managed = {entry["path"] for entry in record["files"]}
        names = {name[len(prefix):] for name in archive.namelist() if name.startswith(prefix)}
        for name in managed | names:
            require(not name.startswith(("doc/", "docs/")), f"Unexpected documentation: {name}")
        for name in ("NesoraVoiceManager.exe", "README.txt", "licenses/manager/TERMS-OF-USE.txt",
                     "licenses/manager/USAGE-GUIDE.txt", "licenses/manager/LICENSE.txt",
                     "licenses/manager/THIRD-PARTY-NOTICES.txt"):
            require(name in managed and name in names, f"Missing manager file: {name}")
        require(archive.read(prefix + "README.txt") == readme, "Stale README")
        print(f"PASS {path}")


if __name__ == "__main__":
    if len(sys.argv) not in (1, 3):
        sys.exit("Usage: ManualCheck.py [manager.zip full.zip]")
    readme = (ROOT / "packaging/README.txt").read_bytes()
    check_source(readme)
    print("PASS README and website guide")
    if len(sys.argv) == 3:
        check_zip(sys.argv[1], "", readme)
        check_zip(sys.argv[2], "NesoraFuru/", readme)
