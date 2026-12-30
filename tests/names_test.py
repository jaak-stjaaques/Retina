#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The firmware is one program in one piece (dinghy.c includes the rest), so two files that each say "static uint32_t x;"
share one x and the compiler says nothing. RETINA 0.0.2 hung on the chip for that: its queue and the USB's had the same
counters. Here: no variable of RETINA's own files may have a name another file uses for one."""
import re
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent / "firmware/src"
OWN = ["retina.h", "eye.h", "eye_link.h", "dinghy.c"]


def variables(path):
    t = re.sub(r"/\*.*?\*/|//[^\n]*", " ", path.read_text(errors="replace"), flags=re.S)
    t = re.sub(r'"(\\.|[^"\\])*"', '""', t)
    t = re.sub(r"(?m)^[ \t]*#(\\\n|[^\n])*", "", t)
    out, depth, cur = set(), 0, ""
    for ch in t:                        # what stands outside every { }, a statement at a time
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                cur += "{}"
        elif depth == 0:
            if ch != ";":
                cur += ch
                continue
            s = re.sub(r"__attribute__\s*\(\(.*?\)\)\)?|\bPOOL\b|\bEYE_POOL\b", " ", cur.split("\n\n")[-1])
            s = re.sub(r"\[[^\]]*\]", "", s)
            m = re.search(r"\bstatic\b(.*)$", s, re.S)
            if m and "(" not in m[1].split("=")[0]:
                for part in m[1].split(","):
                    n = re.search(r"(\w+)\s*(?:=.*)?$", part.strip(), re.S)
                    if n and not n[1].isdigit():
                        out.add(n[1])
            cur = ""
    return out


def main():
    names = {p.name: variables(p) for p in sorted(SRC.iterdir()) if p.suffix in (".c", ".h")}
    assert {"mo_w", "mo_r", "mi_w"} <= names["usb.c"] and {"tab_to", "played_w", "played_r", "seq_buf"} <= names["retina.h"], "the reader of names is broken"
    bad = [(n, a, b) for a in OWN for n in sorted(names[a]) for b in names if b != a and n in names[b] and (b not in OWN or OWN.index(b) > OWN.index(a))]
    for n, a, b in bad:
        print(f"FAIL  {n}: in {a} and in {b}")
    print(f"{sum(len(names[a]) for a in OWN)} variables of RETINA's, {len(bad)} names used twice")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
