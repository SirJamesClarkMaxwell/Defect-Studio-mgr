"""Task 118: cluster-job library scripts write new, complete job folders and never touch the source."""

import shutil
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
import _jobs  # noqa: E402


def run(script, *args):
    return subprocess.run([sys.executable, str(LIBRARY / script), *map(str, args)], cwd=LIBRARY,
                          capture_output=True, text=True, encoding="utf-8")


def incar(path):
    from puntukas.vasp import Incar
    return Incar.from_file(str(path), strict=False)  # VTST tags are puntukas extras


class JobHelpersTests(unittest.TestCase):
    def test_render_fills_placeholders_and_rejects_unknown(self):
        self.assertEqual(_jobs.render("a {{x}} b {{ y }}", {"x": 1, "y": "z"}), "a 1 b z")
        with self.assertRaises(KeyError):
            _jobs.render("{{missing}}", {})

    def test_example_profile_renders_complete_run_job(self):
        profile = _jobs.load_profile(PROFILE)
        with tempfile.TemporaryDirectory() as out:
            text = _jobs.write_run_job(Path(out), profile, "demo", nodes=2).read_text(encoding="utf-8")
        self.assertNotIn("{{", text)
        self.assertIn("--job-name=demo", text)
        self.assertIn("--ntasks=96", text)
        self.assertIn("module load vasp/6.4", text)
        self.assertIn("srun vasp_std", text)

    def test_new_job_dir_refuses_existing(self):
        with tempfile.TemporaryDirectory() as out:
            _jobs.new_job_dir(Path(out), "a")
            with self.assertRaises(FileExistsError):
                _jobs.new_job_dir(Path(out), "a")


@unittest.skipUnless((CALC / "INCAR").is_file(), f"no test calculation in {CALC}")
class JobScriptsTests(unittest.TestCase):
    def setUp(self):
        self.source_files = {p.name: p.stat().st_mtime_ns for p in CALC.iterdir()}

    def tearDown(self):
        self.assertEqual({p.name: p.stat().st_mtime_ns for p in CALC.iterdir()}, self.source_files,
                         "the source calculation must stay untouched")

    def test_relax_writes_inputs_with_updated_tags(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("job_relax.py", "--target", CALC, "--out", out, "--server", PROFILE, "--nsw", 123)
            self.assertEqual(done.returncode, 0, done.stderr)
            job = Path(out) / "relax"
            for name in ("INCAR", "KPOINTS", "POSCAR", "run_computations", "job.json"):
                self.assertTrue((job / name).is_file(), name)
            self.assertEqual(int(incar(job / "INCAR")["NSW"]), 123)
            done = run("job_relax.py", "--target", CALC, "--out", out, "--server", PROFILE)
            self.assertNotEqual(done.returncode, 0, "second run into the same folder must fail")

    def test_scf_and_continue(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("job_scf.py", "--target", CALC, "--out", out, "--server", PROFILE, "--lwave")
            self.assertEqual(done.returncode, 0, done.stderr)
            tags = incar(Path(out) / "scf" / "INCAR")
            self.assertEqual(int(tags["NSW"]), 0)
            self.assertNotIn("ISIF", tags)

            for expected in ("3-continuation-1", "3-continuation-2"):
                done = run("job_continue.py", "--target", CALC, "--out", out, "--server", PROFILE)
                self.assertEqual(done.returncode, 0, done.stderr)
                self.assertTrue((Path(out) / expected / "POSCAR").is_file(), expected)

    def test_neb_copies_images_and_sets_vtst_tags(self):
        with tempfile.TemporaryDirectory() as out:
            images = Path(out) / "images"
            for index in range(4):
                (images / f"{index:02d}").mkdir(parents=True)
                shutil.copy2(CALC / "POSCAR", images / f"{index:02d}" / "POSCAR")
            done = run("job_neb.py", "--target", images, "--out", out, "--server", PROFILE, "--endpoint", CALC,
                       "--final_endpoint", CALC, "--climb")
            self.assertEqual(done.returncode, 0, done.stderr)
            job = Path(out) / "neb"
            tags = incar(job / "INCAR")
            self.assertEqual(int(tags["IMAGES"]), 2)
            self.assertEqual(int(tags["IBRION"]), 3)
            text = (job / "INCAR").read_text(encoding="utf-8").upper()
            self.assertRegex(text, r"ICHAIN\s*=\s*0")
            self.assertRegex(text, r"LCLIMB\s*=\s*\.TRUE\.")
            self.assertFalse((job / "POSCAR").exists())
            self.assertTrue((job / "00" / "OUTCAR").is_file())
            self.assertTrue((job / "03" / "OUTCAR").is_file())
            self.assertFalse((job / "01" / "OUTCAR").exists())

    def test_phonon_fd_writes_displacements_and_one_run_job(self):
        with tempfile.TemporaryDirectory() as out:
            done = run("job_phonon_fd.py", "--target", CALC, "--out", out, "--server", PROFILE, "--new_dephonopy")
            self.assertEqual(done.returncode, 0, done.stderr)
            job = Path(out) / "phonons"
            displaced = list(job.glob("disp-*/POSCAR"))
            self.assertGreater(len(displaced), 0)
            self.assertTrue((job / "phonopy_disp.yaml").is_file())
            self.assertEqual(int(incar(job / "disp-001" / "INCAR")["NSW"]), 0)
            text = (job / "run_computations").read_text(encoding="utf-8")
            self.assertEqual(text.count("srun vasp_std"), len(displaced))

    def test_phonon_fd_old_dephonopy_needs_old_puntukas(self):
        import os

        if os.environ.get("DS_OLD_PUNTUKAS") or (ROOT / "Vendor" / "puntukas_tools").is_dir():
            self.skipTest("old puntukas present - the missing-package path is not reachable")
        with tempfile.TemporaryDirectory() as out:
            done = run("job_phonon_fd.py", "--target", CALC, "--out", out, "--server", PROFILE)
            self.assertEqual(done.returncode, 3)
            self.assertIn("puntukas_tools", done.stderr)
            self.assertEqual(list(Path(out).iterdir()), [], "nothing may be written")


if __name__ == "__main__":
    unittest.main()
