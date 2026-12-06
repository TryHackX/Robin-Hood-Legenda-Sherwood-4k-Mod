"""CHANGELOG.md (repository root) from the per-version release notes release/RELEASE_NOTES_v<X>.md.

Every notes file up to 1.4.0 carries a section "## What's new in <X>" for its own version. This script takes that
section from each file (newest first), dates it by the commit that added the notes file and writes one changelog;
1.0.0 (notes in Polish, without such a section) gets the short English entry below.

Made once on 2026-12-06, when the release pages were cut down to "what to download" and three lines of news: from
1.4.0 on CHANGELOG.md is kept BY HAND (a new version's entry is written at the top), and the release notes only
point to it. Running this again rebuilds the history from the notes as they are now - the short notes of 1.4.0 and
later would replace their full entries, so check the diff before keeping the result.

    python -I tools/make_changelog.py          writes CHANGELOG.md
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REPO = "https://github.com/TryHackX/Robin-Hood-Legenda-Sherwood-4k-Mod"

FIRST = """- First public release.
- Own in-memory DirectDraw + Direct3D 11 presentation instead of the slow wrapper: no lag, borderless window,
  working Alt+Tab, VSync.
- Smooth map scrolling, cursor and character movement at the monitor's refresh rate (the game's logic still runs 25
  times a second).
- HD mode (2560x1440): the map at zoom 2.0, a sharp interface, the map down to the bottom edge; HD graphics made with
  the tools in `tools\\hd\\` from one's own copy of the game.
- Mission interface 2x, minimap in the corner, full-screen menus and dialogs, F10 settings panel; the real processor
  and memory size in the game's options."""


def version_key(v):
    return tuple(int(p) for p in v.split("."))


def added_date(path):
    out = subprocess.run(["git", "log", "--diff-filter=A", "--format=%as", "--", str(path.relative_to(ROOT))],
                         cwd=ROOT, capture_output=True, text=True, check=True).stdout.split()
    return out[-1] if out else ""


def own_section(text, version):
    lines = text.splitlines()
    head = re.compile(r"^## What's new in " + re.escape(version) + r"\s*$")
    for i, line in enumerate(lines):
        if head.match(line):
            body = []
            for nxt in lines[i + 1:]:
                if nxt.startswith("## ") or nxt.startswith("Uninstall:"):
                    break
                body.append(nxt)
            while body and not body[-1].strip():
                body.pop()
            while body and not body[0].strip():
                body.pop(0)
            return "\n".join(body)
    return None


def main():
    notes = {}
    for f in (ROOT / "release").glob("RELEASE_NOTES_v*.md"):
        m = re.fullmatch(r"RELEASE_NOTES_v(\d+(?:\.\d+)+)\.md", f.name)
        if m:
            notes[m.group(1)] = f
    out = ["# Changelog - SherwoodEngineFix", "",
           "Every version of the mod for Robin Hood: The Legend of Sherwood (GOG edition), newest first. Download: the",
           f"[newest release]({REPO}/releases/latest); how to install: [README -> Installation]({REPO}#installation).",
           ""]
    missing = []
    for v in sorted(notes, key=version_key, reverse=True):
        f = notes[v]
        body = FIRST if v == "1.0.0" else own_section(f.read_text(encoding="utf-8"), v)
        if body is None:
            missing.append(v)
            continue
        date = added_date(f)
        out.append(f"## {v}" + (f" - {date}" if date else ""))
        out.append(body)
        out.append("")
    (ROOT / "CHANGELOG.md").write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(f"CHANGELOG.md: {len(notes) - len(missing)} versions" + (f"; no section for {', '.join(missing)}" if missing else ""))
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
