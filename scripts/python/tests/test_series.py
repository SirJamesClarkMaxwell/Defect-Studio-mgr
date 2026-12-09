"""Task 127: series generators write one flat folder per point with run_computations, the two series runners and
series.json, keep the app's INCAR markers at the top, and never touch the source."""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LIBRARY = ROOT / "scripts" / "library"
PROFILE = LIBRARY / "servers_example" / "generic-slurm.yaml"
CALC = ROOT / "test-directory" / "fnv-diamond" / "okeanos" / "data" / "chemical-potentials" / "Ge" / "KPOINTS_CONVERGANCE" / "3"

sys.path.insert(0, str(LIBRARY))
import series_eos  # noqa: E402
import series_kpoints  # noqa: E402
import series_substitution  # noqa: E402
import series_supercell  # noqa: E402


def run(script, *args):
    return subprocess.run([sys.executable, str(LIBRARY / script), *map(str, args)], cwd=LIBRARY,
                          capture_output=True, text=True, encoding="utf-8")


class SeriesHelpersTests(unittest.TestCase):
    def test_strain_grid_includes_one_and_the_ends(self):
        grid = series_eos.strain_grid(0.97, 1.03, 9)
        self.assertEqual(len(grid), 9)
        self.assertIn(1.0, grid)
        self.assertEqual((grid[0], grid[-1]), (0.97, 1.03))

    def test_kspacing_rule_gives_one_along_vacuum(self):
        cell = [[2.5, 0, 0], [-1.25, 2.165, 0], [0, 0, 20.0]]
        self.assertEqual(series_kpoints.grid_from_spacing(__import__("numpy").array(cell), 0.25)[2], 2)
        self.assertEqual(series_kpoints.grid_from_spacing(__import__("numpy").array(cell), 0.5)[2], 1)

    def test_sites_and_spin_states(self):
        symbols = ["B", "B", "N", "C"]
        self.assertEqual(series_substitution.parse_sites("C 1", symbols), [0, 3])
        with self.assertRaises(ValueError):
            series_substitution.parse_sites("9", symbols)
        self.assertEqual(series_substitution.parse_spins("singlet tryplet 3"),
                         [("singlet", 0), ("triplet", 2), ("quartet", 3)])
        self.assertEqual(series_substitution.parse_spins(""), [(None, None)])

    def test_defect_goes_to_the_central_replica(self):
        import numpy as np
        fractional = np.array([[0.0, 0.0, 0.0], [0.5, 0.5, 0.25]])
        index = series_supercell.central_replica(fractional, 0, (3, 3, 1))
        self.assertEqual(index % 2, 0)
        self.assertEqual(index // 2, np.ravel_multi_index((1, 1, 0), (3, 3, 1)))  # shift (1,1): (1/3, 1/3) nearest 0.5


@unittest.skipUnless((CALC / "INCAR").is_file(), f"no test calculation in {CALC}")
class SeriesScriptsTests(unittest.TestCase):
    def setUp(self):
        self.source_files = {p.name: p.stat().st_mtime_ns for p in CALC.iterdir()}

    def tearDown(self):
        self.assertEqual({p.name: p.stat().st_mtime_ns for p in CALC.iterdir()}, self.source_files,
                         "the source calculation must stay untouched")

    def check_series(self, series: Path, kind: str, typ: str) -> dict:
        record = json.loads((series / "series.json").read_text(encoding="utf-8"))
        self.assertEqual(record["kind"], kind)
        for name in ("submit_all.sh", "run_series"):
            text = (series / name).read_text(encoding="utf-8")
            self.assertNotIn("\r", text)
            self.assertIn("General timing and accounting", text)  # finished points are skipped
        for point in record["points"]:
            folder = series / point["name"]
            expected = ("INCAR", "KPOINTS", "POSCAR", "run_computations") + (("POTCAR",) if (CALC / "POTCAR").is_file() else ())
            for name in expected:
                self.assertTrue((folder / name).is_file(), f"{point['name']}/{name}")
            self.assertTrue((folder / "INCAR").read_text(encoding="utf-8").startswith(f"# DefectStudio: typ = {typ}\n"))
        return record

    def test_kpoints_series(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("series_kpoints.py", "--target", CALC, "--out", out, "--server", PROFILE, "--grids", "2x2x2 1x1x1 2x2x2")
            self.assertEqual(done.returncode, 0, done.stderr)
            record = self.check_series(Path(out) / "kpoints", "kpoints", "kpoints_convergence")
            self.assertEqual([p["name"] for p in record["points"]], ["k_1x1x1", "k_2x2x2"])

    def test_eos_series(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("series_eos.py", "--target", CALC, "--out", out, "--server", PROFILE, "--points", "5")
            self.assertEqual(done.returncode, 0, done.stderr)
            record = self.check_series(Path(out) / "eos", "eos", "lattice_eos")
            self.assertIn(1.0, [p["value"] for p in record["points"]])

    def test_aexx_series(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("series_aexx.py", "--target", CALC, "--out", out, "--server", PROFILE, "--values", "0.25 0.3")
            self.assertEqual(done.returncode, 0, done.stderr)
            self.check_series(Path(out) / "aexx", "aexx", "aexx_convergence")
            self.assertIn("AEXX = 0.3", (Path(out) / "aexx" / "aexx_0.300" / "INCAR").read_text(encoding="utf-8"))

    def test_supercell_series(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("series_supercell.py", "--target", CALC, "--out", out, "--server", PROFILE, "--sizes", "2x2x2 1x1x1",
                       "--defect_site", 1, "--defect_element", "Va", "--bulk")
            self.assertEqual(done.returncode, 0, done.stderr)
            series = Path(out) / "supercell"
            record = json.loads((series / "series.json").read_text(encoding="utf-8"))
            self.assertEqual([p["name"] for p in record["points"]], ["1x1x1/bulk", "1x1x1/defect", "2x2x2/bulk", "2x2x2/defect"])
            natoms = {p["name"]: p["natoms"] for p in record["points"]}
            self.assertEqual(natoms["2x2x2/defect"], natoms["2x2x2/bulk"] - 1)
            self.assertEqual(natoms["2x2x2/bulk"], 8 * natoms["1x1x1/bulk"])
            from puntukas.vasp import Kpoints
            source_grid = Kpoints.from_file(str(CALC / "KPOINTS")).grid
            grid = Kpoints.from_file(str(series / "2x2x2" / "defect" / "KPOINTS")).grid
            self.assertEqual(list(grid), [max(1, -(-int(n) // 2)) for n in source_grid])


if __name__ == "__main__":
    unittest.main()
