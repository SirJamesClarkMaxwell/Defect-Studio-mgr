"""One CHGCAR density component as a raw float32 grid for the C++ side (VaspDensityGridBridge).

usage: vasp_density_grid_load.py <chgcar> <component> [<reference_chgcar>]

component: total | magnetization | up | down. With a reference the reference's same component is
subtracted on the same grid (rho(q) - rho(0) and friends). Values are physical densities, e/Ang^3
(puntukas divides the raw rho*Omega by the cell volume). Same output contract as
vasp_orbital_grid_load.py: one JSON line, the grid in a file (C-order, x slowest). Each raw component is
kept in the volumetric cache (volumetric_cache.py) and returned from there with "keepGrid": true; a
difference with a reference goes to a temp file the caller reads and deletes ("keepGrid": false).
"""
from __future__ import annotations

import json
import os
import sys
import tempfile

import numpy as np

import volumetric_cache

COMPONENTS = ("total", "magnetization", "up", "down")


def _read_chgcar(path: str):
    try:
        from puntukas.vasp import Chgcar
    except ImportError as exc:
        print(json.dumps({"error": "puntukas_not_installed", "detail": str(exc)}), file=sys.stderr)
        raise SystemExit(1)
    return Chgcar.from_file(path)


def component_field(chgcar, component: str):
    if component == "total":
        return chgcar.charge_density()
    if component == "magnetization":
        field = chgcar.magnetization_density()
        if isinstance(field, tuple):
            raise ValueError("noncollinear CHGCAR: magnetization is a vector field, pick total")
        return field
    return chgcar.spin_density(component)


def load_component(path: str, component: str):
    """(grid float32, meta, cached .bin path or None, cache hit). Meta: dims, cell, dV, atomCount."""
    key = volumetric_cache.make_key(path, kind="density", component=component)
    hit = volumetric_cache.lookup(key)
    if hit is not None:
        bin_path, meta = hit
        grid = np.fromfile(bin_path, dtype=np.float32).reshape(meta["dims"])
        return grid, meta, bin_path, True

    field = component_field(_read_chgcar(path), component)
    grid = np.ascontiguousarray(field.data, dtype=np.float32)
    meta = {
        "dims": list(grid.shape),
        "cell": field.cell.array.tolist(),
        "dV": float(field.dV),
        "atomCount": len(field.atoms) if field.atoms is not None else 0,
    }
    return grid, meta, volumetric_cache.store(key, grid, meta), False


def load(path: str, component: str, reference: str | None) -> dict:
    if component not in COMPONENTS:
        raise ValueError(f"component must be one of {COMPONENTS}, got {component!r}")
    grid, meta, grid_path, cached = load_component(path, component)
    data = grid.astype(np.float64)
    if reference:
        ref, ref_meta, _, ref_cached = load_component(reference, component)
        if ref.shape != grid.shape:
            raise ValueError(f"grid mismatch: {grid.shape} vs reference {ref.shape}")
        if not np.allclose(ref_meta["cell"], meta["cell"], atol=1e-4):
            raise ValueError("cell mismatch between the CHGCAR and its reference")
        data = data - ref
        cached = cached and ref_cached
        grid_path = None

    keep = grid_path is not None
    if not keep:
        handle, grid_path = tempfile.mkstemp(suffix=".bin", prefix="ds_density_grid_")
        os.close(handle)
        np.ascontiguousarray(data, dtype=np.float32).tofile(grid_path)

    dv = meta["dV"]
    return {
        "gridPath": str(grid_path),
        "keepGrid": keep,
        "cached": cached,
        "dims": meta["dims"],
        "cell": meta["cell"],
        "integral": float(data.sum() * dv),
        "absIntegral": float(np.abs(data).sum() * dv),
        "min": float(data.min()),
        "max": float(data.max()),
        "atomCount": meta["atomCount"],
    }


def main() -> int:
    if len(sys.argv) not in (3, 4):
        raise SystemExit(__doc__.splitlines()[2])
    payload = load(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) == 4 else None)
    print(json.dumps(payload))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
