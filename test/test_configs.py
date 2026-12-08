import json
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]


class ConfigsTest(unittest.TestCase):
    def test_every_id_is_three_digits_with_a_setup(self):
        ids = [row["id"] for row in json.loads((REPO / "test/configs.json").read_text())]
        setups = sorted(p.name for p in (REPO / "test/setup").glob("setup_*.sh"))
        self.assertEqual(
            [i for i in ids if not (isinstance(i, str) and re.fullmatch(r"\d{3}", i))], []
        )
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(sorted(f"setup_{i}.sh" for i in ids), setups)


if __name__ == "__main__":
    unittest.main()
