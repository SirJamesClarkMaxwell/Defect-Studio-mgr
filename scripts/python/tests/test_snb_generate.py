"""Task 119: snb_generate.py - clear message without shakenbreak, real generation when it is installed."""

import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LIBRARY = ROOT / "scripts" / "library"
PROFILE = LIBRARY / "servers_example" / "generic-slurm.yaml"
CALC = ROOT / "test-directory" / "fnv-diamond" / "okeanos" / "data" / "chemical-potentials" / "Ge" / "KPOINTS_CONVERGANCE" / "3"
HAS_SNB = importlib.util.find_spec("shakenbreak") is not None


def run(*args):
    return subprocess.run([sys.executable, str(LIBRARY / "snb_generate.py"), *map(str, args)], cwd=LIBRARY,
                          capture_output=True, text=True, encoding="utf-8")


@unittest.skipUnless((CALC / "INCAR").is_file(), f"no test calculation in {CALC}")
class SnbGenerateTests(unittest.TestCase):
    @unittest.skipIf(HAS_SNB, "shakenbreak is installed - the missing-package path is not reachable")
    def test_missing_shakenbreak_exits_with_clear_message(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("--target", CALC, "--out", out, "--server", PROFILE, "--bulk", CALC)
            self.assertEqual(done.returncode, 3)
            self.assertIn("shakenbreak", done.stderr)
            self.assertEqual(list(Path(out).iterdir()), [], "nothing may be written")

    @unittest.skipUnless(HAS_SNB, "shakenbreak not installed")
    def test_bulk_as_defect_is_a_clear_error(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("--target", CALC, "--out", out, "--server", PROFILE, "--bulk", CALC)
            self.assertEqual(done.returncode, 2)
            self.assertIn("nie rozpoznał defektu", done.stderr)

    @unittest.skipUnless(HAS_SNB, "shakenbreak not installed")
    def test_generates_unperturbed_and_distortions(self):
        from pymatgen.core import Structure

        with tempfile.TemporaryDirectory() as tmp:
            defect = Path(tmp) / "vacancy"
            defect.mkdir()
            for name in ("INCAR", "KPOINTS"):
                (defect / name).write_bytes((CALC / name).read_bytes())
            structure = Structure.from_file(str(CALC / "POSCAR"))
            structure.remove_sites([0])
            structure.to(filename=str(defect / "POSCAR"), fmt="poscar")
            out = Path(tmp) / "out"
            done = run("--target", defect, "--out", out, "--server", PROFILE, "--bulk", CALC, "--charges", "0")
            self.assertEqual(done.returncode, 0, done.stderr)
            runs = list(out.glob("snb/*/*/POSCAR"))
            self.assertTrue(any(p.parent.name == "Unperturbed" for p in runs), runs)
            # neutral Ge vacancy: 0 extra electrons -> SnB gives Rattled + Dimer, no Bond_Distortion_x%
            self.assertTrue({"Rattled", "Dimer"} <= {p.parent.name for p in runs}, runs)
            self.assertTrue(all((p.parent / "run_computations").is_file() for p in runs))


if __name__ == "__main__":
    unittest.main()
