#!/usr/bin/env python3
"""A snapshot of the public API of the host module, to protect the projects that take it (SubVulpes).

The snapshot lists every declaration of a few headers: the macros, the types and the functions, in a
normalized form (no comments, one space between words). The check compares the headers with the saved
file docs/api-snapshot.txt:

    removed or changed   a name that the snapshot has is gone, or its text differs: the check fails
    extended             a struct with new members at the end, or an enum with new values at the end:
                         allowed, and listed
    added                a new name: allowed, and listed

A removal or a change needs a decision of a person: change the API version (HOST_API in wire.h, or the
protocol), write the change in docs/changes-for-hosts.md, and run --update --allow-break.

Usage:
    python -I tools/api_snapshot.py              check
    python -I tools/api_snapshot.py --update     write the snapshot (refuses when the check fails)
    python -I tools/api_snapshot.py --update --allow-break
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SNAPSHOT = ROOT / "docs" / "api-snapshot.txt"
# The headers that a project outside this repository takes or calls.
HEADERS = ["src/host/host.h", "src/host/host_request.h", "src/common/wire.h", "src/common/content_limits.h"]


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def squash(text):
    return re.sub(r"\s+", " ", text).strip()


def statements(code):
    """Split code (no preprocessor lines, no comments) into top level statements."""
    out, depth, start = [], 0, 0
    for i, c in enumerate(code):
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        elif c == ";" and depth == 0:
            out.append(code[start:i + 1])
            start = i + 1
    return [squash(s) for s in out if squash(s)]


def name_of(statement):
    m = re.match(r"^typedef\s+(?:struct|enum|union)\b.*\}\s*(\w+)\s*;$", statement)
    if m:
        return "type " + m.group(1)
    m = re.match(r"^(?:struct|enum|union)\s+(\w+)\s*\{", statement)
    if m:
        return "type " + m.group(1)
    m = re.match(r"^typedef\b.*?\(\s*\*\s*(\w+)\s*\)", statement)
    if m:
        return "type " + m.group(1)
    m = re.match(r"^typedef\b.*?(\w+)\s*;$", statement)
    if m:
        return "type " + m.group(1)
    m = re.match(r"^[^=(]*?(\w+)\s*\(", statement)
    if m:
        return "function " + m.group(1)
    m = re.match(r"^.*?(\w+)\s*(?:\[[^\]]*\])?\s*(?:=.*)?;$", statement)
    return ("data " + m.group(1)) if m else "unknown " + statement[:40]


def parse_header(text):
    """Return {key: normalized text} for the macros, types and functions of a header."""
    text = strip_comments(text).replace("\\\n", " ")
    entries, code = {}, []
    guard = None
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("#"):
            m = re.match(r"#\s*define\s+(\w+)(\([^)]*\))?\s*(.*)$", stripped)
            if m:
                if guard is None:
                    guard = m.group(1)
                    continue  # the include guard
                entries[f"define {m.group(1)}"] = squash(f"#define {m.group(1)}{m.group(2) or ''} {m.group(3)}")
            elif re.match(r"#\s*ifndef\s+(\w+)", stripped) and guard is None:
                guard = None
            continue
        code.append(line)
    for statement in statements("\n".join(code)):
        if statement.startswith("extern \"C\""):
            continue
        entries[name_of(statement)] = statement
    return entries


def members(text, opener):
    m = re.match(r"^(.*?\{)(.*)(\}[^}]*)$", text)
    if not m:
        return None
    head, body, tail = m.groups()
    parts = [p.strip() for p in (body.split(";") if opener == ";" else body.split(",")) if p.strip()]
    return head, parts, tail


def extended(old, new):
    """True when new is old with members added at the end of a struct or an enum."""
    for sep in (";", ","):
        a, b = members(old, sep), members(new, sep)
        if a and b and a[0] == b[0] and a[2] == b[2] and len(b[1]) > len(a[1]) and b[1][:len(a[1])] == a[1]:
            return True
    return False


def current():
    entries = {}
    for header in HEADERS:
        for key, text in parse_header((ROOT / header).read_text(encoding="utf-8")).items():
            entries[f"{header} :: {key}"] = text
    return entries


def load(path):
    entries = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        header, key, text = line.split(" :: ", 2)
        entries[f"{header} :: {key}"] = text
    return entries


def compare(old, new):
    """Return (broken, extended, added): lists of text lines."""
    broken, grown, added = [], [], []
    for key, text in old.items():
        if key not in new:
            broken.append(f"removed: {key}")
        elif new[key] != text:
            (grown if extended(text, new[key]) else broken).append(f"{'extended' if extended(text, new[key]) else 'changed'}: {key}")
    for key in new:
        if key not in old:
            added.append(f"added: {key}")
    return broken, grown, added


def write(path, entries):
    lines = ["# The public API of the host module. Written by tools/api_snapshot.py --update. Do not edit by hand."]
    lines += [f"{key} :: {text}" for key, text in sorted(entries.items())]
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--update", action="store_true")
    parser.add_argument("--allow-break", action="store_true")
    args = parser.parse_args(argv)
    new = current()
    if not SNAPSHOT.exists():
        if not args.update:
            print("api_snapshot: no snapshot yet, run --update", file=sys.stderr)
            return 1
        write(SNAPSHOT, new)
        print(f"api_snapshot: wrote {len(new)} entries")
        return 0
    broken, grown, added = compare(load(SNAPSHOT), new)
    for line in broken + grown + added:
        print(line)
    if broken and not (args.update and args.allow_break):
        print(f"api_snapshot: {len(broken)} break(s) of the API. Change the version, write docs/changes-for-hosts.md, "
              "and run --update --allow-break.", file=sys.stderr)
        return 1
    if args.update:
        write(SNAPSHOT, new)
        print(f"api_snapshot: wrote {len(new)} entries")
    elif grown or added:
        print(f"api_snapshot: ok, {len(grown)} extended and {len(added)} added (run --update to record them)")
    else:
        print(f"api_snapshot: ok, {len(new)} entries")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
