"""Task 129: primitive / conventional cell of a bulk through puntukas Symmetry (cell_standardize.py)."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
import cell_standardize  # noqa: E402

A = 5.657
DIAMOND = [[0, 0, 0], [0, .5, .5], [.5, 0, .5], [.5, .5, 0], [.25, .25, .25], [.25, .75, .75], [.75, .25, .75], [.75, .75, .25]]


def payload(lattice, sites, element="Ge"):
    return {"lattice": lattice, "sites": [{"element": element, "fractional": s} for s in sites]}


class CellStandardizeTests(unittest.TestCase):
    def test_diamond_primitive_has_two_atoms_and_quarter_volume(self):
        import numpy as np
        result = cell_standardize.standardize(payload([[A, 0, 0], [0, A, 0], [0, 0, A]], DIAMOND), "primitive", 1e-3)
        self.assertEqual(result["natoms_out"], 2)
        self.assertIn("227", result["spacegroup"])
        self.assertAlmostEqual(abs(np.linalg.det(result["lattice"])), A ** 3 / 4, places=3)

    def test_primitive_back_to_conventional(self):
        h = A / 2
        primitive = cell_standardize.standardize(payload([[0, h, h], [h, 0, h], [h, h, 0]], [[0, 0, 0], [.25, .25, .25]]),
                                                 "conventional", 1e-3)
        self.assertEqual(primitive["natoms_out"], 8)
        self.assertAlmostEqual(primitive["lattice"][0][0], A, places=3)


if __name__ == "__main__":
    unittest.main()
