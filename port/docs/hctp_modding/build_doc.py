"""Joins the section files of this folder into port/docs/HCTP_MODDING.md.
Run from anywhere:  python port/docs/hctp_modding/build_doc.py
Each section's headings go one level down; the section's own title becomes a numbered chapter."""
import re, pathlib
here = pathlib.Path(__file__).resolve().parent
out = here.parent / "HCTP_MODDING.md"
files = sorted(p for p in here.glob("[1-9]*.md"))
intro = (here / "01_intro.md").read_text(encoding="utf-8").rstrip()
parts, toc = [], []
for n, p in enumerate(files, 1):
    lines, fence, title = [], False, None
    for line in p.read_text(encoding="utf-8").splitlines():
        if line.lstrip().startswith("```"):
            fence = not fence
        if not fence and line.startswith("#"):
            if title is None and line.startswith("# "):
                title = re.sub(r"^\d+\.\s*", "", line[2:].strip())
                line = f"# {n}. {title}"
                toc.append(f"{n}. [{title}](#{n}-" + re.sub(r"[^a-z0-9 -]", "", title.lower()).replace(" ", "-") + f")  (`hctp_modding/{p.name}`)")
            else:
                line = "#" + line
        lines.append(line)
    parts.append("\n".join(lines).rstrip())
text = intro + "\n\n## Contents\n\n" + "\n".join(toc) + "\n\n---\n\n" + "\n\n---\n\n".join(parts) + "\n"
out.write_text(text, encoding="utf-8", newline="\n")
print(out, len(text), "chars,", len(files), "sections")
