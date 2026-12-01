"""Every test case is unique: no RUN(...) of test/test_*.cpp and no
NEG_EXPECT_REJECTED(...) of test/negative/ appears twice, in the same file or
in two, once comments are dropped and whitespace is collapsed."""

import collections
import re
import unittest
from pathlib import Path

TEST = Path(__file__).resolve().parent


def calls(path, name):
    """(line, argument text) of each name(...) in path."""
    text = re.sub(r"//[^\n]*", "", path.read_text())
    for m in re.finditer(rf"\b{name}\(", text):
        i, depth, quote = m.end(), 1, None
        while depth:
            c = text[i]
            if quote:
                if c == "\\":
                    i += 1
                elif c == quote:
                    quote = None
            elif c in "\"'":
                quote = c
            elif c in "()":
                depth += 1 if c == "(" else -1
            i += 1
        yield (
            text.count("\n", 0, m.start()) + 1,
            " ".join(text[m.end() : i - 1].split()),
        )


class UniqueCases(unittest.TestCase):
    def test_no_duplicate_case(self):
        where = collections.defaultdict(list)
        for pattern, name in (
            ("test_*.cpp", "RUN"),
            ("negative/*.cpp", "NEG_EXPECT_REJECTED"),
        ):
            for path in sorted(TEST.glob(pattern)):
                for line, case in calls(path, name):
                    where[case].append(f"{path.relative_to(TEST.parent)}:{line}")
        self.assertGreater(len(where), 100)  # the scan found the cases
        dups = [f"{case}: {', '.join(at)}" for case, at in where.items() if len(at) > 1]
        self.assertFalse(dups, "duplicated test cases:\n" + "\n".join(dups))


if __name__ == "__main__":
    unittest.main()
