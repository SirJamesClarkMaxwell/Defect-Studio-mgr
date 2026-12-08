"""
---
name: Przesunięcia atomów
description: Przesunięcie każdego atomu (najbliższy obraz) między dwiema strukturami o tej samej kolejności atomów, np. POSCAR i CONTCAR.
category: Struktura
target: none
params:
  - {name: reference, type: file, default: "", label: "Struktura odniesienia"}
  - {name: structure, type: file, default: "", label: "Struktura"}
outputs: [tsv]
---
Wynik: displacements.tsv (indeks, symbol, dx, dy, dz, |d| w Å). puntukas Atoms.displacements_from.
"""
import argparse
from pathlib import Path

import numpy as np

from _vasp_walk import write_tsv


def main() -> int:
    parser = argparse.ArgumentParser(description="Per-atom minimum-image displacements between two structures.")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--target", type=Path)
    parser.add_argument("--reference", type=Path, required=True)
    parser.add_argument("--structure", type=Path, required=True)
    args = parser.parse_args()

    from puntukas.core import Atoms

    reference = Atoms.from_file(str(args.reference))
    structure = Atoms.from_file(str(args.structure))
    if len(reference) != len(structure):
        raise SystemExit(f"różna liczba atomów: {len(reference)} vs {len(structure)}")
    displacements = structure.displacements_from(reference)
    norms = np.linalg.norm(displacements, axis=1)
    symbols = list(structure.symbols)
    rows = [[i + 1, symbols[i], *np.round(displacements[i], 6), round(float(norms[i]), 6)] for i in range(len(norms))]

    out = args.out / "displacements.tsv"
    write_tsv(out, ["index", "symbol", "dx_A", "dy_A", "dz_A", "d_A"], rows)
    top = int(np.argmax(norms))
    print(f"{len(rows)} atomów, max {norms[top]:.4f} Å (atom {top + 1} {symbols[top]}) -> {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
