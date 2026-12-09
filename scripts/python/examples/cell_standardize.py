"""Primitive or conventional (standardized) cell of a structure, through puntukas Symmetry (spglib).

Usage: cell_standardize.py <payload.json> <primitive|conventional> <symprec>
payload.json: {"lattice": [[ax,ay,az],[bx,by,bz],[cx,cy,cz]], "sites": [{"element": "C", "fractional": [x,y,z]}, ...]}
Prints one JSON line: {"lattice": ..., "sites": ..., "spacegroup": "Fd-3m (227)", "natoms_in": N, "natoms_out": M}.
"""
from __future__ import annotations

import json
import sys


def standardize(payload: dict, kind: str, symprec: float) -> dict:
    from puntukas.core import Atoms
    from puntukas.symmetry import Symmetry

    atoms = Atoms(symbols=[site["element"] for site in payload["sites"]],
                  scaled_positions=[site["fractional"] for site in payload["sites"]],
                  cell=payload["lattice"], pbc=True)
    symmetry = Symmetry(atoms, symprec=symprec)
    cell = symmetry.primitive_atoms() if kind == "primitive" else symmetry.standardized_atoms(to_primitive=False)
    return {
        "lattice": [[float(v) for v in row] for row in cell.cell.array],
        "sites": [{"element": str(symbol), "fractional": [float(v) % 1.0 for v in position]}
                  for symbol, position in zip(cell.symbols, cell.scaled_positions)],
        "spacegroup": f"{symmetry.international_symbol} ({symmetry.spacegroup_number})",
        "natoms_in": len(atoms),
        "natoms_out": len(cell),
    }


def main() -> int:
    payload_path, kind, symprec = sys.argv[1], sys.argv[2], float(sys.argv[3])
    if kind not in {"primitive", "conventional"}:
        print(f"unknown cell kind {kind!r}", file=sys.stderr)
        return 2
    with open(payload_path, encoding="utf-8") as handle:
        payload = json.load(handle)
    print(json.dumps(standardize(payload, kind, symprec)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
