from pathlib import Path
import unittest

import pbf
from _pbf import _hash128


class PageBloomFilterTest(unittest.TestCase):
    def test_filter(self):
        pbf.test()

    def test_hash_vectors(self):
        vectors = Path(__file__).resolve().parents[1] / "rust/tests/data/hash128.txt"
        for line in vectors.read_text(encoding="ascii").splitlines():
            key, low, high = line.split()
            with self.subTest(key=key):
                data = b"" if key == "-" else bytes.fromhex(key)
                self.assertEqual(_hash128(data), (int(low, 16), int(high, 16)))


if __name__ == "__main__":
    unittest.main()
