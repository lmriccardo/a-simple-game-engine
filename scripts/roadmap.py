#!/usr/bin/env python3
"""Roadmap bookkeeping: move a doc between now/next/later/done, then regenerate
every list that mirrors the folders.

  roadmap.py start <slug>   next/ (or later/) -> now/
  roadmap.py done  <slug>   now/ -> done/
  roadmap.py sync           regenerate the generated blocks only
  roadmap.py check          fail on dangling links or missing markers

Generated blocks sit between <!-- roadmap:NAME --> and <!-- /roadmap:NAME -->
in docs/roadmap/README.md (now, next, done) and README.md (status).
A doc may carry <!-- name: ... --> and <!-- summary: ... --> under its title;
otherwise the title and the first sentence of its Goal section are used.
"""
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RM = ROOT / "docs" / "roadmap"
LINK = re.compile(r"\]\(([^)#\s]+)(#[^)\s]*)?\)")


def read(p):
    raw = Path(p).read_bytes()
    return raw.decode("utf-8").replace("\r\n", "\n"), b"\r\n" in raw


def write(p, text, crlf):
    Path(p).write_bytes((text.replace("\n", "\r\n") if crlf else text).encode("utf-8"))


def slug_of(p):
    return re.sub(r"^\d+-", "", Path(p).stem)


def docs(folder):
    return sorted((RM / folder).glob("*.md"))


def meta(p):
    t, _ = read(p)
    title = re.sub(r"\s+[—-]\s+Phase \d+$", "", re.match(r"# (.+)", t).group(1).strip())
    name = re.search(r"<!-- name: (.+?) -->", t)
    summ = re.search(r"<!-- summary: (.+?) -->", t)
    if not summ:
        g = re.search(r"## Goals?\n+(.+?)(?:\n\n|\Z)", t, re.S)
        flat = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", " ".join(g.group(1).split())) if g else ""
        summ = re.match(r"(.{1,160}?[.!?])(?:\s|$)", flat)
    return (name.group(1) if name else title), (summ.group(1) if summ else "")


def item(p, base, summary=True):
    name, summ = meta(p)
    summ = summ if summary else ""
    rel = os.path.relpath(p, base).replace("\\", "/")
    return f"[{name}]({rel})" + (f": {summ}" if summ else "")


def block(text, name, body):
    pat = re.compile(rf"(<!-- roadmap:{name} -->\n).*?(<!-- /roadmap:{name} -->)", re.S)
    if not pat.search(text):
        sys.exit(f"missing marker roadmap:{name}")
    return pat.sub(lambda m: m.group(1) + body + m.group(2), text)


def sync():
    p = RM / "README.md"
    t, crlf = read(p)
    for f in ("now", "next", "done"):
        ps = docs(f)
        if f == "next":
            body = "".join(f"{i}. {item(d, RM)}\n" for i, d in enumerate(ps, 1))
        else:
            body = "".join(f"- {item(d, RM, f == 'now')}\n" for d in ps)
        t = block(t, f, body or "- Nothing.\n")
    write(p, t, crlf)

    p = ROOT / "README.md"
    t, crlf = read(p)
    now = "".join(f"- 🚧 {meta(d)[0]}\n" for d in docs("now"))
    nxt = ", ".join(meta(d)[0] for d in docs("next"))
    body = now + (f"- 📋 Next: {nxt}. See [docs/roadmap](docs/roadmap/README.md) for the full plan.\n" if nxt else "")
    write(p, block(t, "status", body), crlf)


def relink(old, new):
    """Rewrite every relative link that pointed at `old` so it points at `new`."""
    for p in list(RM.rglob("*.md")) + [ROOT / "README.md", ROOT / "CLAUDE.md"]:
        here = (RM / new).parent if p == RM / new else p.parent
        t, crlf = read(p)
        src_dir = (RM / old).parent if p == RM / new else p.parent

        def fix(m):
            tgt = m.group(1)
            if tgt.startswith(("http", "mailto")):
                return m.group(0)
            if Path(os.path.normpath(src_dir / tgt)) == RM / old:
                tgt = os.path.relpath(RM / new, here).replace("\\", "/")
            elif p == RM / new:  # file moved: keep its other links valid
                tgt = os.path.relpath(os.path.normpath(src_dir / tgt), here).replace("\\", "/")
            return "](" + tgt + (m.group(2) or "") + ")"

        n = LINK.sub(fix, t)
        if n != t:
            write(p, n, crlf)


def move(slug, srcs, dst):
    for f in srcs:
        for p in docs(f):
            if slug_of(p) == slug:
                new = Path(dst) / f"{slug}.md"
                subprocess.run(["git", "mv", str(p), str(RM / new)], check=True, cwd=ROOT)
                relink(p.relative_to(RM), new)
                return p.relative_to(RM), new
    sys.exit(f"no doc '{slug}' in {', '.join(srcs)}")


def check():
    bad = []
    for p in RM.rglob("*.md"):
        t, _ = read(p)
        for m in LINK.finditer(t):
            if not m.group(1).startswith(("http", "mailto")) and not (p.parent / m.group(1)).exists():
                bad.append(f"{p.relative_to(ROOT)} -> {m.group(1)}")
    for line in bad:
        print(line)
    sync()  # fails on a missing marker
    return 1 if bad else 0


if __name__ == "__main__":
    cmd, *arg = sys.argv[1:] or ["sync"]
    if cmd == "start":
        print("moved", *move(arg[0], ["next", "later"], "now"))
    elif cmd == "done":
        print("moved", *move(arg[0], ["now"], "done"))
    elif cmd == "check":
        sys.exit(check())
    elif cmd != "sync":
        sys.exit(__doc__)
    sync()
