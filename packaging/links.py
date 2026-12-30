"""Check that relative links in the documentation reach an existing file and heading."""
from pathlib import Path
import posixpath
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
LINK = re.compile(r"\]\(([^)\s]+)\)")
FENCE = re.compile(r"^(```|~~~).*?^\1[^\n]*$", re.M | re.S)


def anchors(text):
    """Return the heading anchors GitHub generates for a Markdown document."""
    found, seen = set(), {}
    for title in re.findall(r"^#{1,6}[ \t]+(.+?)[ \t]*#*$", FENCE.sub("", text), re.M):
        title = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", title)
        slug = re.sub(r"[^\w\- ]", "", title.strip().lower()).replace(" ", "-")
        count = seen.get(slug, 0)
        seen[slug] = count + 1
        found.add(f"{slug}-{count}" if count else slug)
    return found


def problem(doc, link):
    """Return what is wrong with one link of a repository document, or None."""
    if re.match(r"[a-z][a-z0-9+.-]*:", link, re.I):
        return None
    name, _, anchor = link.partition("#")
    path = posixpath.normpath(posixpath.join(posixpath.dirname(doc), name)) if name else doc
    target = ROOT / path
    if path.startswith("../") or not target.exists():
        return f"Broken link in {doc}: {link}"
    if anchor and target.suffix == ".md" and anchor not in anchors(target.read_text(encoding="utf-8")):
        return f"Link to a missing heading in {doc}: {link}"
    return None


def main():
    docs = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z", "*.md"], check=True,
                          capture_output=True).stdout.decode().split("\0")
    links = [(doc, link) for doc in docs if doc
             for link in LINK.findall(FENCE.sub("", (ROOT / doc).read_text(encoding="utf-8")))]
    problems = [text for doc, link in links if (text := problem(doc, link))]
    for text in problems:
        print("FAIL", text)
    if not links:
        sys.exit("No links found")
    print(f"{len(links)} links checked, {len(problems)} broken")
    sys.exit(bool(problems))


if __name__ == "__main__":
    main()
