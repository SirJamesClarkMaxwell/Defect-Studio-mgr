"""Many orbital grids in one process: WAVECAR opened once, every grid stored in the volumetric cache.

usage: vasp_orbital_grid_batch.py <calculation_directory> <ikpt> <spin:band> [<spin:band> ...]

Prints one JSON line {"grids": [...], "errors": [...]}; each grid item is the vasp_orbital_grid_load.py payload
plus "spin" and "band". A failing pair (e.g. spin 1 of a non-spin-polarized WAVECAR) goes to "errors" and the
rest still loads.
"""
from __future__ import annotations

import json
import sys

from vasp_orbital_grid_load import OrbitalGridLoader


def main() -> int:
    if len(sys.argv) < 4:
        raise SystemExit(__doc__.splitlines()[2])
    loader = OrbitalGridLoader(sys.argv[1])
    ikpt = int(sys.argv[2])
    grids, errors = [], []
    for pair in sys.argv[3:]:
        spin, band = (int(value) for value in pair.split(":"))
        try:
            grids.append(dict(loader.load(spin, ikpt, band), spin=spin, band=band))
        except SystemExit:
            raise
        except Exception as exc:  # one bad pair must not lose the others
            errors.append({"spin": spin, "band": band, "message": f"{type(exc).__name__}: {exc}"})
    print(json.dumps({"grids": grids, "errors": errors}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
