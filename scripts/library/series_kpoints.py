"""
---
name: Seria - zbieżność KPOINTS
description: Seria SCF z różnymi siatkami k (z listy albo z odstępów k jak KSPACING) z obliczenia źródłowego; reszta wejścia bez zmian. Każdy punkt ma run_computations, seria submit_all.sh i run_series. Nic nie wysyła.
category: Serie
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: grids, type: string, default: "", label: "Siatki, np. 2x2x1 3x3x1 4x4x1 (puste = z odstępów)"}
  - {name: spacings, type: string, default: "0.5 0.4 0.3 0.25 0.2 0.15", label: "Odstępy k [1/Å] (jak KSPACING)"}
  - {name: gamma, type: bool, default: true, label: "Siatka centrowana w Γ"}
  - {name: name, type: string, default: "kpoints", label: "Nazwa folderu serii"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [series]
---
INCAR dostaje NSW = 0, IBRION = -1, LWAVE/LCHARG = .FALSE.; struktura z CONTCAR, jeśli jest. Siatka z odstępu:
N_i = max(1, ceil(|b_i| / odstęp)), |b_i| z 2π (definicja KSPACING w VASP), więc oś z próżnią dostaje 1.
"""
import argparse
import math
import sys

import numpy as np

from _jobs import add_common_arguments, load_profile, new_job_dir, set_incar_tag
from _series import load_source, read_markers, summary, write_point, write_series


def grid_from_spacing(cell: np.ndarray, spacing: float) -> tuple:
    """VASP's KSPACING rule: N_i = max(1, ceil(|b_i| / spacing)), b = 2π (A^-1)^T."""
    reciprocal = 2 * np.pi * np.linalg.inv(cell).T
    return tuple(max(1, math.ceil(np.linalg.norm(b) / spacing - 1e-9)) for b in reciprocal)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate a k-point convergence series.")
    add_common_arguments(parser)
    parser.add_argument("--grids", default="")
    parser.add_argument("--spacings", default="0.5 0.4 0.3 0.25 0.2 0.15")
    parser.add_argument("--gamma", action="store_true")
    args = parser.parse_args()

    from puntukas.vasp import Kpoints

    profile = load_profile(args.server)
    source = load_source(args.target)
    cell = np.asarray(source.atoms.cell.array, dtype=float)
    if args.grids.strip():
        grids = [tuple(int(n) for n in word.lower().split("x")) for word in args.grids.split()]
        spacing_of = {}
    else:
        spacing_of = {}
        for spacing in sorted((float(value) for value in args.spacings.split()), reverse=True):
            spacing_of.setdefault(grid_from_spacing(cell, spacing), spacing)  # coarsest spacing giving the grid
        grids = list(spacing_of)
    grids = sorted(dict.fromkeys(grids), key=lambda grid: (grid[0] * grid[1] * grid[2], grid))
    if not grids:
        print("Brak siatek: podaj siatki albo odstępy.", file=sys.stderr)
        return 2

    series = new_job_dir(args.out, args.name or "kpoints")
    points = []
    for grid in grids:
        name = "k_" + "x".join(str(n) for n in grid)
        calc = source.copy()
        calc.kpoints = Kpoints.monkhorst(grid, centred=args.gamma)
        for tag, value in {"NSW": 0, "IBRION": -1, "LWAVE": False, "LCHARG": False}.items():
            set_incar_tag(calc.incar, tag, value)
        write_point(calc, series / name, args.target, {**read_markers(args.target), "typ": "kpoints_convergence"})
        point = {"name": name, "value": grid[0] * grid[1] * grid[2], "grid": list(grid)}
        if grid in spacing_of:
            point["spacing"] = spacing_of[grid]
        points.append(point)

    write_series(series, kind="kpoints", parameter="k-points", unit="", points=points, profile=profile,
                 job_prefix=args.target.name + "-k", script="series_kpoints.py", params=vars(args), sources=[args.target],
                 nodes=args.nodes or None, walltime=args.walltime or None)
    print(summary(series, points, profile))
    return 0


if __name__ == "__main__":
    sys.exit(main())
