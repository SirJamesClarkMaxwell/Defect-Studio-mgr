"""
---
name: Zbierz energie
description: TOTEN, zbieżność, max siła, ISPIN, NIONS i ENCUT dla każdego obliczenia VASP (folder z OUTCAR) w drzewie.
category: VASP
target: folder
params:
  - {name: max_depth, type: int, default: 4, min: 0, max: 20, label: "Głębokość"}
  - {name: only_converged, type: bool, default: false, label: "Tylko zbieżne"}
outputs: [tsv]
---
Wynik: energies.tsv w folderze wyników (ścieżki względem --target). Odczyt przez puntukas (VaspOutput).
"""
import argparse
import sys
from pathlib import Path

from _vasp_walk import calculation_dirs, incar_value, write_tsv


def main() -> int:
    parser = argparse.ArgumentParser(description="Collect VASP total energies under a folder.")
    parser.add_argument("--target", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--max_depth", type=int, default=4)
    parser.add_argument("--only_converged", action="store_true")
    args = parser.parse_args()

    from puntukas.vasp import VaspOutput

    rows, failed = [], 0
    for directory in calculation_dirs(args.target, args.max_depth):
        try:
            output = VaspOutput(str(directory))
            energy = output.get_total_energy()
            converged = output.converged
            max_force = output.get_max_force()
            atoms = output.get_atoms()
        except Exception as exc:  # one unreadable run must not stop the table
            print(f"pominięto {directory}: {type(exc).__name__}: {exc}", file=sys.stderr)
            failed += 1
            continue
        if args.only_converged and not converged:
            continue
        rows.append([str(directory.relative_to(args.target)) or ".", energy, converged, max_force,
                     incar_value(directory, "ISPIN"), len(atoms) if atoms is not None else "",
                     incar_value(directory, "ENCUT")])

    out = args.out / "energies.tsv"
    write_tsv(out, ["path", "toten_eV", "converged", "max_force_eV_A", "ISPIN", "NIONS", "ENCUT"], rows)
    print(f"{len(rows)} obliczeń -> {out}" + (f" ({failed} nieczytelnych)" if failed else ""))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
