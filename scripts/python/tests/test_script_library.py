"""Task 117: library scripts in scripts/library run with the app's calling convention."""

import csv
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LIBRARY = ROOT / "scripts" / "library"
GE = ROOT / "test-directory" / "fnv-diamond" / "okeanos" / "data" / "chemical-potentials" / "Ge" / "KPOINTS_CONVERGANCE"


def run(script, *args):
    return subprocess.run([sys.executable, str(LIBRARY / script), *map(str, args)], cwd=LIBRARY,
                          capture_output=True, text=True, encoding="utf-8")


def read_tsv(path):
    with open(path, encoding="utf-8") as handle:
        return list(csv.DictReader(handle, delimiter="\t"))


class ScriptLibraryTests(unittest.TestCase):
    def test_every_manifest_script_has_help_and_manifest(self):
        scripts = [p for p in LIBRARY.glob("*.py") if p.read_text(encoding="utf-8").lstrip().startswith('"""\n---')]
        self.assertGreaterEqual(len(scripts), 4)
        for script in scripts:
            done = run(script.name, "--help")
            self.assertEqual(done.returncode, 0, f"{script.name}: {done.stderr}")
            try:
                import yaml
            except ImportError:
                continue
            block = script.read_text(encoding="utf-8").split("---")[1]
            manifest = yaml.safe_load(block)
            self.assertIn("name", manifest, script.name)

    @unittest.skipUnless(GE.is_dir(), f"no test data in {GE}")
    def test_collect_energies_and_relaxation_check_on_real_runs(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("collect_energies.py", "--target", GE, "--out", out, "--max_depth", "2")
            self.assertEqual(done.returncode, 0, done.stderr)
            rows = read_tsv(Path(out) / "energies.tsv")
            self.assertGreater(len(rows), 0)
            self.assertTrue(all(float(row["toten_eV"]) < 0 for row in rows))

            done = run("relaxation_check.py", "--target", GE, "--out", out, "--max_depth", "2")
            self.assertEqual(done.returncode, 0, done.stderr)
            self.assertEqual(len(read_tsv(Path(out) / "relaxations.tsv")), len(rows))

    @unittest.skipUnless((GE / "3" / "POSCAR").is_file(), "no POSCAR test data")
    def test_structure_diff_same_structure_is_zero(self):
        poscar = GE / "3" / "POSCAR"
        with tempfile.TemporaryDirectory() as out:
            done = run("structure_diff.py", "--out", out, "--reference", poscar, "--structure", poscar)
            self.assertEqual(done.returncode, 0, done.stderr)
            rows = read_tsv(Path(out) / "displacements.tsv")
            self.assertEqual(len(rows), 8)
            self.assertTrue(all(float(row["d_A"]) == 0.0 for row in rows))


if __name__ == "__main__":
    unittest.main()
