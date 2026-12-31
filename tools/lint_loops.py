#!/usr/bin/env python3
"""Finds loops over a part of a value that is gone before the loop starts. Exit status 1 on a hit.

    tools/lint_loops.py

    for (const auto& [k, v] : doc.value("names", json::object()).items())     // wrong
    for (const auto whole = doc.value("names", json::object()); const auto& [k, v] : whole.items())

In the first loop value() gives a value of its own, and items() refers to it. A compiler that follows C++23's rule for
such a loop (GCC 15, Clang 19) keeps the value until the loop ends; an earlier one (GCC 14, which the project builds
with too) does not, and the loop reads freed memory. The loops found are those over a part (.items(), .at("key"),
["key"]) of what a call with arguments gives. A call of at() is left out: it refers to what it is called on.
A build with GCC 15 and STARSPEED_FAST_CHECKS=ON follows the earlier rule, so its tests meet the loops not found here.
"""
import re
import subprocess
import sys

LOOP = re.compile(r"\bfor \(")
PART = re.compile(r'\s*(?:\.items\(\)|\.at\("|\[")')
CALL = re.compile(r"(\w+)(?:<[^<>]*>)?$")


def closing(text, at):
    """The place of the bracket that closes the one at `at`, strings passed over."""
    depth = 0
    while at < len(text):
        c = text[at]
        if c == '"':
            at += 1
            while at < len(text) and text[at] != '"':
                at += 2 if text[at] == "\\" else 1
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                return at
        at += 1
    return -1


def dangles(over):
    """Whether what a loop goes over is a part of what a call with arguments gives."""
    at = 0
    while at < len(over):
        if over[at] not in "([{":
            at += 1
            continue
        end = closing(over, at)
        if end < 0:
            return False
        called = CALL.search(over[:at])
        if (over[at] == "(" and called and called[1] != "at" and over[at + 1:end].strip()
                and PART.match(over, end + 1)):
            return True
        at = end + 1
    return False


files = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--",
                        "*.cpp", "*.h", ":!third_party"], capture_output=True, text=True, check=True).stdout.split("\0")
hits = []
for path in filter(None, files):
    try:
        with open(path, encoding="utf-8") as f:
            text = f.read()
    except FileNotFoundError:  # (deleted, and not yet committed)
        continue
    for loop in LOOP.finditer(text):
        end = closing(text, loop.end() - 1)
        head = text[loop.end():end]
        colon = re.search(r"(?<!:):(?!:)", head)
        if end > 0 and colon and dangles(head[colon.end():]):
            hits.append(f"{path}:{text.count(chr(10), 0, loop.start()) + 1}: {' '.join(head.split())}")
if hits:
    print("lint: a loop over a part of a value that is gone before the loop starts (name the value first:")
    print("  for (const auto whole = call(...); const auto& one : whole.items())):")
    print("\n".join(hits))
    sys.exit(1)
