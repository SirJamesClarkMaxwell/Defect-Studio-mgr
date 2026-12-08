"""
---
name: Sprawdź relaksacje
description: Dla każdej relaksacji w drzewie - zbieżność, max siła wobec EDIFFG, liczba kroków jonowych; ostrzega o niezbieżnych.
category: VASP
target: folder
params:
  - {name: max_depth, type: int, default: 4, min: 0, max: 20, label: "Głębokość"}
  - {name: force_limit, type: float, default: 0.0, min: 0.0, max: 1.0, label: "Próg siły [eV/Å] (0 = z EDIFFG)"}
outputs: [tsv]
---
Wynik: relaxations.tsv (status OK / NIEZBIEŻNA / SIŁA). Odczyt przez puntukas.
"""
import argparse
import sys
from pathlib import Path

from _vasp_walk import calculation_dirs, incar_value, write_tsv


def main() -> int:
    parser = argparse.ArgumentParser(description="Check VASP relaxations under a folder.")
    parser.add_argument("--target", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--max_depth", type=int, default=4)
    parser.add_argument("--force_limit", type=float, default=0.0)
    args = parser.parse_args()

    from puntukas.vasp import VaspOutput

    rows, problems = [], 0
    for directory in calculation_dirs(args.target, args.max_depth):
        try:
            output = VaspOutput(str(directory))
            converged = output.converged
            max_force = output.get_max_force()
        except Exception as exc:
            print(f"pominięto {directory}: {type(exc).__name__}: {exc}", file=sys.stderr)
            continue
        ediffg = incar_value(directory, "EDIFFG")
        limit = args.force_limit or (abs(ediffg) if ediffg is not None and ediffg < 0 else None)
        status = "OK"
        if not converged:
            status = "NIEZBIEŻNA"
        elif limit is not None and max_force is not None and max_force > limit:
            status = "SIŁA"
        problems += status != "OK"
        rows.append([str(directory.relative_to(args.target)) or ".", status, converged, max_force, limit,
                     incar_value(directory, "NSW"), incar_value(directory, "IBRION")])

    out = args.out / "relaxations.tsv"
    write_tsv(out, ["path", "status", "converged", "max_force_eV_A", "force_limit_eV_A", "NSW", "IBRION"], rows)
    print(f"{len(rows)} obliczeń, {problems} do sprawdzenia -> {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
