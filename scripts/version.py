#!/usr/bin/env python3
"""Propose or apply the next ASGE and editor versions.

  version.py check [--minor]   what the commits since the last tag call for
  version.py apply [--minor]   write it into CMakeLists.txt (no commit, no tag)

Tags look like v0.10.2e2.0 (engine e editor). Whether a change is big enough for a
minor (a new system, a refactor, a breaking change, a behavioural change in the engine)
is a judgement the caller makes and passes as --minor; a breaking commit (`feat!:` or a
BREAKING CHANGE footer) counts too. Both only apply when src/ changed: otherwise the
engine keeps its version, so an editor-only change never bumps it. Otherwise src/
changes bump the patch. Editor: unchanged unless editor/ changed, then +0.1 (1.9 rolls
to 2.0), however big the change.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CMAKE = ROOT / "CMakeLists.txt"
ENGINE = re.compile(r"(project\(asge VERSION )(\d+)\.(\d+)\.(\d+)")
EDITOR = re.compile(r"(set\(ASGE_EDITOR_VERSION )(\d+)\.(\d+)\)")


def git(*a):
    return subprocess.run(["git", *a], cwd=ROOT, capture_output=True, text=True, check=True).stdout


def current():
    t = CMAKE.read_bytes().decode()
    return tuple(map(int, ENGINE.search(t).groups()[1:])), tuple(map(int, EDITOR.search(t).groups()[1:]))


def propose(minor):
    tag = git("describe", "--tags", "--abbrev=0", "--match", "v*e*").strip()
    m = re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)e(\d+)\.(\d+)", tag)
    eng, edi = tuple(map(int, m.groups()[:3])), tuple(map(int, m.groups()[3:]))
    files = git("diff", "--name-only", f"{tag}..HEAD").split()
    msgs = git("log", f"{tag}..HEAD", "--format=%B%x00").split("\0")
    breaking = any(re.match(r"\w+(\(.+\))?!:", s.strip()) or "BREAKING CHANGE" in s for s in msgs)
    src = any(f.startswith("src/") for f in files)
    editor = any(f.startswith("editor/") for f in files)
    if src and (minor or breaking):
        new_eng, why = (eng[0], eng[1] + 1, 0), "minor: " + ("requested" if minor else "breaking commit")
    elif src:
        new_eng, why = (eng[0], eng[1], eng[2] + 1), "patch: src/ changed"
    else:
        new_eng, why = eng, "src/ untouched"
    new_edi = edi
    if editor:
        new_edi = (edi[0], edi[1] + 1) if edi[1] < 9 else (edi[0] + 1, 0)
    return tag, eng, edi, new_eng, new_edi, why, editor


def fmt(e, d):
    return f"{'.'.join(map(str, e))}e{'.'.join(map(str, d))}"


if __name__ == "__main__":
    cmd = (sys.argv[1:] or ["check"])[0]
    tag, eng, edi, ne, nd, why, editor = propose("--minor" in sys.argv)
    print(f"last tag {tag}; CMake has {fmt(*current())}")
    print(f"engine {'.'.join(map(str, eng))} -> {'.'.join(map(str, ne))} ({why})")
    print(f"editor {'.'.join(map(str, edi))} -> {'.'.join(map(str, nd))} "
          f"({'editor/ changed' if editor else 'editor/ untouched'})")
    print(f"next tag v{fmt(ne, nd)}")
    if cmd == "apply":
        if current() == (ne, nd):
            sys.exit("CMakeLists.txt already has this version")
        if (ne, nd) == (eng, edi):
            sys.exit("nothing to bump")
        t = CMAKE.read_bytes().decode()
        t = ENGINE.sub(lambda m: m.group(1) + ".".join(map(str, ne)), t, count=1)
        t = EDITOR.sub(lambda m: m.group(1) + ".".join(map(str, nd)) + ")", t, count=1)
        CMAKE.write_bytes(t.encode())
        print(f"updated CMakeLists.txt; commit as 'build(versioning): :bookmark: version {fmt(ne, nd)}'")
    elif cmd != "check":
        sys.exit(__doc__)
