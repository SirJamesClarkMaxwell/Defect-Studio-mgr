"""Task 115: on-disk volumetric cache (volumetric_cache.py) and its use by the grid loaders."""

import json
import os
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
EXAMPLES = ROOT / "scripts" / "python" / "examples"
sys.path.insert(0, str(EXAMPLES))

import volumetric_cache  # noqa: E402

WAVECAR_DIR = ROOT / "test-directory" / "NewProject" / "dimer" / "exc_ms" / "triplet_HSE"


def run_script(name, *args, cache):
    env = dict(os.environ, DS_VOLUMETRIC_CACHE=str(cache))
    started = time.perf_counter()
    done = subprocess.run([sys.executable, str(EXAMPLES / name), *map(str, args)], cwd=EXAMPLES, env=env,
                          capture_output=True, text=True, check=True)
    return json.loads(done.stdout.strip().splitlines()[-1]), time.perf_counter() - started


class CacheTestBase(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.cache = self.root / "cache"
        self.previous = os.environ.get("DS_VOLUMETRIC_CACHE")
        os.environ["DS_VOLUMETRIC_CACHE"] = str(self.cache)

    def tearDown(self):
        if self.previous is None:
            os.environ.pop("DS_VOLUMETRIC_CACHE", None)
        else:
            os.environ["DS_VOLUMETRIC_CACHE"] = self.previous
        self.temp.cleanup()


class VolumetricCacheTests(CacheTestBase):
    def test_key_changes_with_source_content_and_params(self):
        source = self.root / "WAVECAR"
        source.write_bytes(b"abc")
        key = volumetric_cache.make_key(source, band=1)
        self.assertEqual(key, volumetric_cache.make_key(source, band=1))
        self.assertNotEqual(key, volumetric_cache.make_key(source, band=2))
        source.write_bytes(b"abcd")
        self.assertNotEqual(key, volumetric_cache.make_key(source, band=1))

    def test_store_lookup_round_trip_and_truncated_entry(self):
        grid = np.arange(24, dtype=np.float32).reshape(2, 3, 4)
        key = "a" * 40
        path = volumetric_cache.store(key, grid, {"energy": 1.5})
        bin_path, meta = volumetric_cache.lookup(key)
        self.assertEqual(path, bin_path)
        self.assertEqual(meta["dims"], [2, 3, 4])
        self.assertEqual(meta["energy"], 1.5)
        self.assertEqual(bin_path.read_bytes(), grid.tobytes())
        bin_path.write_bytes(grid.tobytes()[:-4])
        self.assertIsNone(volumetric_cache.lookup(key))
        self.assertIsNone(volumetric_cache.lookup("b" * 40))

    def test_evict_removes_oldest_entries_only(self):
        grid = np.zeros(256, dtype=np.float32)
        for index, stem in enumerate(("1" * 40, "2" * 40, "3" * 40)):
            volumetric_cache.store(stem, grid, {})
            for suffix in (".bin", ".json"):
                os.utime(self.cache / f"{stem}{suffix}", (1000 + index, 1000 + index))
        foreign = self.cache / "notes.bin"
        foreign.write_bytes(b"x" * 5000)
        volumetric_cache.evict(max_bytes=2 * 1100)
        self.assertFalse((self.cache / f"{'1' * 40}.bin").exists())
        self.assertTrue((self.cache / f"{'3' * 40}.bin").exists())
        self.assertTrue(foreign.exists())

    def test_density_load_twice_hits_cache_with_same_numbers(self):
        try:
            from puntukas.core import Atoms
            from puntukas.vasp import VolumetricFile
        except ImportError as exc:
            self.skipTest(f"puntukas missing: {exc}")
        atoms = Atoms("C2", positions=[[0, 0, 0], [0.9, 0.9, 0.9]], cell=np.eye(3) * 3.6)
        rng = np.random.default_rng(1)
        chgcar = self.root / "CHGCAR"
        VolumetricFile(atoms, (4, 5, 6), [rng.random((4, 5, 6)) * 10]).write(chgcar)
        first, _ = run_script("vasp_density_grid_load.py", chgcar, "total", cache=self.cache)
        second, _ = run_script("vasp_density_grid_load.py", chgcar, "total", cache=self.cache)
        self.assertFalse(first["cached"])
        self.assertTrue(second["cached"])
        self.assertTrue(second["keepGrid"])
        for field in ("dims", "cell", "integral", "absIntegral", "min", "max", "atomCount"):
            self.assertEqual(first[field], second[field], field)
        self.assertEqual(Path(first["gridPath"]).read_bytes(), Path(second["gridPath"]).read_bytes())

        difference, _ = run_script("vasp_density_grid_load.py", chgcar, "total", chgcar, cache=self.cache)
        self.assertFalse(difference["keepGrid"])
        self.assertAlmostEqual(difference["absIntegral"], 0.0)
        Path(difference["gridPath"]).unlink()


@unittest.skipUnless((WAVECAR_DIR / "WAVECAR").is_file(), f"no WAVECAR in {WAVECAR_DIR}")
class OrbitalCacheTests(CacheTestBase):
    def test_orbital_load_twice_and_batch(self):
        first, cold = run_script("vasp_orbital_grid_load.py", WAVECAR_DIR, 0, 0, 1, cache=self.cache)
        second, warm = run_script("vasp_orbital_grid_load.py", WAVECAR_DIR, 0, 0, 1, cache=self.cache)
        print(f"\norbital grid: first {cold:.2f} s, cached {warm:.2f} s", file=sys.stderr)
        self.assertFalse(first["cached"])
        self.assertTrue(second["cached"])
        self.assertEqual(first["dims"], second["dims"])
        self.assertEqual(Path(first["gridPath"]).read_bytes(), Path(second["gridPath"]).read_bytes())

        batch, _ = run_script("vasp_orbital_grid_batch.py", WAVECAR_DIR, 0, "0:1", "0:2", "7:1", cache=self.cache)
        self.assertEqual([(g["spin"], g["band"], g["cached"]) for g in batch["grids"]], [(0, 1, True), (0, 2, False)])
        self.assertEqual([(e["spin"], e["band"]) for e in batch["errors"]], [(7, 1)])


if __name__ == "__main__":
    unittest.main()
