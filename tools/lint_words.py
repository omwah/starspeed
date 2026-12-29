#!/usr/bin/env python3
"""Checks the files of words (docs/modding/words.md) against the code. Exit status 1 on a fault.

    tools/lint_words.py

1. Each file has one text to a line, with no escapes but \\" \\\\ and \\n (the build puts the lines into the
   programs as they stand), and no key twice.
2. Each key the code asks for by its whole name, tr("key") or lua_fail(state, "key"), is in a file.
3. Each key of the files of messages stands somewhere in the code. (The window's keys are often put together from
   parts, so they are not held to this.)
"""
import re
import subprocess
import sys

MESSAGES = ["lang/en.json", "app/studio/lang/commands/en.json"]
WINDOW = "app/studio/lang/en.json"
LINE = re.compile(r'  "([a-z0-9_.]+)": "((?:[^"\\]|\\["\\n])*)"(,?)')

faults = []
where = {}
for path in MESSAGES + [WINDOW]:
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    texts = [i for i, line in enumerate(lines) if line.startswith("  ")]
    for i, line in enumerate(lines):
        if line in ("", "{", "}"):
            continue
        read = LINE.fullmatch(line)
        if not read or (read[3] == "") != (i == texts[-1]):
            faults.append(f'{path}:{i + 1}: not one text on its line, as   "key": "text",')
        elif read[1] in where:
            faults.append(f"{path}:{i + 1}: {read[1]} is also in {where[read[1]]}")
        else:
            where[read[1]] = f"{path}:{i + 1}"

code = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "--", "*.cpp", "*.h"],
                      capture_output=True, text=True, check=True).stdout.split("\0")
quoted = set()
for path in code:
    if not path or path.startswith(("third_party/", "tests/")) or "/tests/" in path:
        continue
    try:
        with open(path, encoding="utf-8") as f:
            text = f.read()
    except FileNotFoundError:
        continue
    quoted.update(re.findall(r'"([a-z0-9_.]+)"', text))
    for found in re.finditer(r'\b(?:tr\(|lua_fail\(\s*[^,"]+,)\s*"([^"]*)"\s*[,)]', text):
        if found[1] not in where:
            line = text.count("\n", 0, found.start()) + 1
            faults.append(f"{path}:{line}: no file of words has the key {found[1]}")
for key, at in where.items():
    if not at.startswith(WINDOW) and key not in quoted:
        faults.append(f"{at}: no code asks for {key}")

if faults:
    print("lint: the files of words:")
    print("\n".join(faults))
    sys.exit(1)
