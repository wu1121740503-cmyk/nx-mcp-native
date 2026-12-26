"""Collapse the 'blank line after every line' spacing that breaks GitHub tables.

Files where nearly every content line is followed by a blank line came from the
package export; inside them a single blank line means 'originally adjacent
lines' (join) and two or more mean an intentional paragraph break (keep one).
Files already normally formatted are detected by ratio and left untouched.
"""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
changed = []
skipped = []

for p in sorted(ROOT.rglob("*.md")):
    if ".git" in p.parts:
        continue
    raw = p.read_bytes()
    text = raw.decode("utf-8")
    lines = text.split("\n")
    content_idx = [i for i, l in enumerate(lines) if l.strip()]
    if len(content_idx) < 3:
        skipped.append((p, "too small"))
        continue
    followed = sum(1 for i in content_idx if i + 1 < len(lines) and not lines[i + 1].strip())
    ratio = followed / len(content_idx)
    if ratio < 0.7:
        skipped.append((p, f"ratio {ratio:.2f}"))
        continue

    out = []
    i, n = 0, len(lines)
    while i < n:
        line = lines[i]
        if not line.strip():
            out.append("") if (out and out[-1] != "") else None
            i += 1
            continue
        out.append(line)
        j = i + 1
        blanks = 0
        while j < n and not lines[j].strip():
            blanks += 1
            j += 1
        if j < n:  # another content line follows
            if blanks >= 2:
                out.append("")
            # blanks == 1 -> originally adjacent: join
        i = j
    # strip trailing blank run to a single newline
    while out and not out[-1]:
        out.pop()
    new_text = "\n".join(out) + "\n"
    if new_text != text:
        p.write_bytes(new_text.encode("utf-8"))
        changed.append((p, ratio, len(lines), len(out)))

print(f"normalized: {len(changed)} files")
for p, ratio, before, after in changed:
    print(f"  {p.as_posix()}  ratio={ratio:.2f}  {before}->{after} lines")
print(f"skipped: {len(skipped)} files")
for p, why in skipped:
    print(f"  {p.as_posix()}  ({why})")
