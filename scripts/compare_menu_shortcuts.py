#!/usr/bin/env python3
"""Compare two private macOS Accessibility menu shortcut captures, in menu order."""

import argparse
from collections import Counter, defaultdict
from difflib import SequenceMatcher
import json
from pathlib import Path
import sys


def read_capture(paths):
    menus = {}
    for path in paths:
        per_file = defaultdict(list)
        # Return and Tab are legal *key values*. Universal newline handling or
        # splitting on every tab would turn those bindings into malformed rows.
        lines = path.read_bytes().decode("utf-8").split("\n")
        for line_number, line in enumerate(lines, 1):
            line = line.removesuffix("\r")
            if not line and line_number == len(lines):
                continue
            try:
                menu, title, binding = line.split("\t", 2)
                key, modifier = binding.rsplit("\t", 1)
                if not menu or not title or len(key) != 1 or not modifier.isascii() or not modifier.isdecimal():
                    raise ValueError
                mask = int(modifier)
                if mask > 15:
                    raise ValueError
            except ValueError:
                raise ValueError(f"{path}:{line_number}: invalid menu shortcut row") from None
            per_file[menu].append((title, key, mask))

        if not per_file:
            raise ValueError(f"{path}: empty capture")
        repeated = menus.keys() & per_file.keys()
        if repeated:
            raise ValueError(f"Menu captured twice on the same side: {', '.join(sorted(repeated))}")
        menus.update(per_file)
    return menus


def compare(reference, candidate):
    report = {}
    for menu in sorted(reference.keys() | candidate.keys()):
        left = reference.get(menu, [])
        right = candidate.get(menu, [])
        changes = []
        for op, a, b, c, d in SequenceMatcher(None, left, right, autojunk=False).get_opcodes():
            if op != "equal":
                changes.append({"reference_row": a + 1, "reference": left[a:b],
                                "candidate_row": c + 1, "candidate": right[c:d]})
        left_chords = Counter((key, mask) for _, key, mask in left)
        right_chords = Counter((key, mask) for _, key, mask in right)
        report[menu] = {
            "reference_count": len(left),
            "candidate_count": len(right),
            "identical_rows": sum((Counter(left) & Counter(right)).values()),
            "shared_chords": sum((left_chords & right_chords).values()),
            "changes": changes,
        }
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", nargs="+", type=Path, required=True)
    parser.add_argument("--candidate", nargs="+", type=Path, required=True)
    args = parser.parse_args()
    try:
        report = compare(read_capture(args.reference), read_capture(args.candidate))
    except (ValueError, OSError) as error:
        parser.exit(2, f"{error}\n")
    print(json.dumps(report, ensure_ascii=True, indent=2))
    return int(any(menu["changes"] for menu in report.values()))


if __name__ == "__main__":
    sys.exit(main())
