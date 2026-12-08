from __future__ import annotations

import json
import os
import pathlib
import sys
import tempfile

import volumetric_cache


def _import_vasp_output():
    import pread_compat  # noqa: F401  (WAVECAR reads on Windows)
    try:
        from puntukas.vasp import VaspOutput
    except ImportError as exc:
        print(json.dumps({"error": "puntukas_not_installed", "detail": str(exc)}), file=sys.stderr)
        raise SystemExit(1)
    return VaspOutput


def wavefunction_source(directory: pathlib.Path) -> pathlib.Path | None:
    """The file VaspOutput.wavecar reads: WAVECAR, else its vaspwave.h5 twin (cache key source)."""
    for name in ("WAVECAR", "vaspwave.h5"):
        if (directory / name).is_file():
            return directory / name
    return None


def _payload(grid_path, keep: bool, meta: dict, cached: bool) -> dict:
    return {
        "gridPath": str(grid_path),
        "keepGrid": keep,
        "cached": cached,
        "dims": meta["dims"],
        "cell": meta["cell"],
        "energy": meta["energy"],
        "occupation": meta["occupation"],
    }


def compute_orbital_grid(output, ispin: int, ikpt: int, band: int):
    # wavefunction() returns a PlaneWaveField; to_real_space() FFTs it onto the reader's own
    # minimal fast grid. The real part keeps the wavefunction's sign, which is needed for +/- lobe
    # isosurface coloring, unlike |psi|^2 which discards it.
    # `band` here is VASP's own 1-based number (matching OUTCAR/EIGENVAL and the orbital table in
    # vasp_output_load.py's _orbitals_payload) - Wavecar.wavefunction indexes the WAVECAR band array
    # 0-based, hence the -1. Keep this in sync with that other conversion: this is the grid-fetch
    # counterpart to the same band the table already displays.
    field = output.wavecar.wavefunction(ispin, ikpt, max(band - 1, 0))
    real_space = field.to_real_space()
    grid = real_space.data.real.astype("float32")
    meta = {
        "cell": real_space.cell.array.tolist(),
        "energy": float(field.meta["energy"]),
        "occupation": float(field.meta["occupation"]),
    }
    return grid, meta


class OrbitalGridLoader:
    """Serves (spin, kpoint, band) grids from the volumetric cache; opens WAVECAR only on the first miss."""

    def __init__(self, directory: str):
        self.directory = pathlib.Path(directory).resolve()
        self.source = wavefunction_source(self.directory)
        self._output = None

    def _wavecar_output(self):
        if self._output is None:
            self._output = _import_vasp_output().from_directory(str(self.directory))
            if self._output.wavecar is None:
                raise FileNotFoundError("Missing wavecar")
        return self._output

    def load(self, ispin: int, ikpt: int, band: int) -> dict:
        key = None
        if self.source is not None:
            key = volumetric_cache.make_key(self.source, kind="orbital", spin=ispin, kpoint=ikpt, band=band)
            hit = volumetric_cache.lookup(key)
            if hit is not None:
                return _payload(hit[0], True, hit[1], True)

        grid, meta = compute_orbital_grid(self._wavecar_output(), ispin, ikpt, band)
        meta["dims"] = list(grid.shape)
        cached_path = volumetric_cache.store(key, grid, meta) if key is not None else None
        if cached_path is not None:
            return _payload(cached_path, True, meta, False)

        # Grid is too large for a JSON-line payload (up to tens of MB) - write it as a raw contiguous
        # float32 file (C-order, x slowest/z fastest) and hand back the path; the caller reads it and
        # deletes it (keepGrid false).
        handle, grid_path = tempfile.mkstemp(suffix=".bin", prefix="ds_orbital_grid_")
        os.close(handle)
        grid.tofile(grid_path)
        return _payload(grid_path, False, meta, False)


def load_orbital_grid_payload(directory: str, ispin: int, ikpt: int, band: int) -> dict:
    return OrbitalGridLoader(directory).load(ispin, ikpt, band)


def main() -> int:
    if len(sys.argv) < 5:
        raise SystemExit(
            "usage: vasp_orbital_grid_load.py <calculation_directory> <ispin> <ikpt> <band>")

    directory = sys.argv[1]
    ispin = int(sys.argv[2])
    ikpt = int(sys.argv[3])
    band = int(sys.argv[4])

    payload = load_orbital_grid_payload(directory, ispin, ikpt, band)
    print(json.dumps(payload))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
