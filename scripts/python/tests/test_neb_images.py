"""Task 120: NEB image building (IDPP + POSCAR writing in atom order) and reading back."""

import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

SCRIPT = Path(__file__).resolve().parents[1] / "examples" / "neb_images.py"
CELL = np.eye(3) * 6.0
START = np.array([[0.0, 0.0, 0.0], [1.5, 0.0, 0.0], [0.0, 1.5, 0.0], [3.0, 3.0, 3.0]])
END = START.copy()
END[3] = [4.0, 3.0, 3.0]
END[1] = [1.5, 0.3, 0.0]


def run(request: dict, directory: str):
    path = Path(directory) / "request.json"
    path.write_text(json.dumps(request), encoding="utf-8")
    done = subprocess.run([sys.executable, str(SCRIPT), str(path)], capture_output=True, text=True, encoding="utf-8")
    return done, json.loads(done.stdout.strip().splitlines()[-1])


def linear(count):
    return [(START + (END - START) * t).tolist() for t in np.linspace(0.0, 1.0, count)]


@unittest.skipUnless(importlib.util.find_spec("ase"), "ASE not installed")
class NebImagesTests(unittest.TestCase):
    def test_idpp_keeps_endpoints_and_fixed_atom(self):
        images = linear(3)
        images[1][3] = [3.5, 3.4, 3.0]  # curve point off the straight line
        request = {"op": "build", "cell": CELL.tolist(), "symbols": ["C", "N", "C", "N"], "images": images,
                   "idpp": True, "fixed": [3], "fmax": 0.05, "steps": 100}
        with tempfile.TemporaryDirectory() as directory:
            done, result = run(request, directory)
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        out = np.array(result["images"])
        self.assertEqual(out.shape, (3, 4, 3))
        np.testing.assert_allclose(out[0], START, atol=1e-12)
        np.testing.assert_allclose(out[-1], END, atol=1e-12)
        np.testing.assert_allclose(out[1][3], [3.5, 3.4, 3.0], atol=1e-12)

    def test_write_keeps_atom_order_wraps_and_reads_back(self):
        images = linear(4)
        images[2][0] = [-0.5, 0.0, 0.0]  # outside the cell: written wrapped
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory) / "neb"
            request = {"op": "build", "cell": CELL.tolist(), "symbols": ["C", "N", "C", "N"], "images": images,
                       "out": str(out), "provenance": {"mode": "linear"}}
            done, _ = run(request, directory)
            self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
            self.assertEqual(sorted(p.name for p in out.iterdir()), ["00", "01", "02", "03", "neb_images.json"])

            done, again = run(request, directory)
            self.assertEqual(done.returncode, 1, "a non-empty output folder must be refused")
            self.assertIn("error", again)

            done, read = run({"op": "read", "folder": str(out)}, directory)
            self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        self.assertEqual([image["index"] for image in read["images"]], [0, 1, 2, 3])
        self.assertEqual(read["images"][0]["symbols"], ["C", "N", "C", "N"])
        np.testing.assert_allclose(read["images"][2]["positions"][0], [5.5, 0.0, 0.0], atol=1e-6)
        np.testing.assert_allclose(read["images"][3]["positions"], END, atol=1e-6)

    def test_bad_request_reports_json_error(self):
        with tempfile.TemporaryDirectory() as directory:
            done, result = run({"op": "build", "cell": np.eye(3).tolist(), "symbols": ["C"], "images": [[[0, 0, 0]]]},
                               directory)
        self.assertEqual(done.returncode, 1)
        self.assertIn("error", result)


if __name__ == "__main__":
    unittest.main()
