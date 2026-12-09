"""
---
name: Seria - EOS (BB, RV)
description: Punkty E(V) do dopasowania Birch-Murnaghan i Rose-Vinet - komórka skalowana izotropowo, x = L/L0 z [min, max] (zawsze z x = 1), ISIF 2. Każdy punkt ma run_computations, seria submit_all.sh i run_series. Nic nie wysyła.
category: Serie
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: x_min, type: float, default: 0.97, min: 0.8, max: 1.0, label: "x min (L/L0)"}
  - {name: x_max, type: float, default: 1.03, min: 1.0, max: 1.2, label: "x max (L/L0)"}
  - {name: points, type: int, default: 9, min: 5, max: 41, label: "Liczba punktów"}
  - {name: relax_ions, type: bool, default: false, label: "Relaksacja jonów (IBRION 2) zamiast punktu pojedynczego"}
  - {name: name, type: string, default: "eos", label: "Nazwa folderu serii"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [series]
---
Każdy punkt skaluje komórkę i pozycje ułamkowe obliczenia źródłowego (jak puntukas equation_of_state), nigdy
geometrii poprzedniego punktu. ISIF 2 liczy tensor naprężeń, więc dopasowanie korzysta z E(V) i P(V).
"""
import argparse
import sys

import numpy as np

from _jobs import add_common_arguments, load_profile, new_job_dir, set_incar_tag
from _series import load_source, read_markers, summary, write_point, write_series


def strain_grid(x_min: float, x_max: float, count: int) -> list:
    """`count` points over [x_min, x_max] that always include x = 1 (the fit reads E0, V0 there)."""
    left = max(2, round(count * (1 - x_min) / max(x_max - x_min, 1e-9)) + 1)
    right = max(2, count - left + 1)
    values = np.concatenate([np.linspace(x_min, 1.0, left), np.linspace(1.0, x_max, right)[1:]])
    return [round(float(x), 6) for x in values]


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate an equation-of-state volume series.")
    add_common_arguments(parser)
    parser.add_argument("--x_min", type=float, default=0.97)
    parser.add_argument("--x_max", type=float, default=1.03)
    parser.add_argument("--points", type=int, default=9)
    parser.add_argument("--relax_ions", action="store_true")
    args = parser.parse_args()
    if not args.x_min < 1.0 < args.x_max:
        print("Potrzebne x min < 1 < x max.", file=sys.stderr)
        return 2

    profile = load_profile(args.server)
    source = load_source(args.target)
    cell0 = np.asarray(source.atoms.cell.array, dtype=float)
    fractional = np.asarray(source.atoms.scaled_positions, dtype=float)
    relax = {"IBRION": 2, "NSW": 100} if args.relax_ions else {"IBRION": -1, "NSW": 0}

    series = new_job_dir(args.out, args.name or "eos")
    points = []
    for x in strain_grid(args.x_min, args.x_max, args.points):
        name = f"x_{x:.4f}"
        calc = source.copy()
        calc.atoms.cell = cell0 * x
        calc.atoms.scaled_positions = fractional
        for tag, value in {"ISIF": 2, **relax, "LWAVE": False, "LCHARG": False, "SYSTEM": f"{x:.6f}*L0"}.items():
            set_incar_tag(calc.incar, tag, value)
        write_point(calc, series / name, args.target, {**read_markers(args.target), "typ": "lattice_eos"})
        points.append({"name": name, "value": x, "volume": float(abs(np.linalg.det(cell0)) * x ** 3)})

    write_series(series, kind="eos", parameter="x = L/L0", unit="", points=points, profile=profile,
                 job_prefix=args.target.name + "-eos", script="series_eos.py", params=vars(args), sources=[args.target],
                 nodes=args.nodes or None, walltime=args.walltime or None)
    print(summary(series, points, profile))
    return 0


if __name__ == "__main__":
    sys.exit(main())
