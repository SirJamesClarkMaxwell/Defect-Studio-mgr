"""NEB images for the Diffusion panel (task 120): `neb_images.py <request.json>`, one JSON line on stdout.

op "read":  {"op": "read", "folder": dir} -> {"images": [{"index", "cell", "symbols", "positions", "source"}]}
            from subfolders 00..NN (CONTCAR when non-empty, else POSCAR), through puntukas.
op "build": {"op": "build", "cell": 3x3, "symbols": [...], "images": [[[x, y, z], ...], ...] (cartesian Å, ends
            included, already a starting guess), "idpp": bool, "fixed": [atoms kept where the request puts them],
            "fmax": 0.1, "steps": 200, "out": dir or null, "provenance": {...} -> out/neb_images.json}
            -> {"images": [...]} ; with "out", writes out/00..NN/POSCAR in the given atom order (no sorting,
            so every image matches the endpoint POTCAR). IDPP = ASE idpp_interpolate on the given images
            (not re-interpolated), endpoints never move.
Errors: {"error": "..."} and exit code 1.
"""
import json
import re
import sys
from pathlib import Path


def read_images(folder: Path) -> dict:
    from puntukas.core import Atoms

    images = []
    for directory in sorted(p for p in folder.iterdir() if p.is_dir() and re.fullmatch(r"\d{2}", p.name)):
        contcar = directory / "CONTCAR"
        source = contcar if contcar.is_file() and contcar.stat().st_size > 0 else directory / "POSCAR"
        if not source.is_file():
            continue
        atoms = Atoms.from_file(source)
        images.append({"index": int(directory.name), "cell": [list(map(float, row)) for row in atoms.cell],
                       "symbols": list(atoms.symbols), "positions": atoms.positions.tolist(),
                       "source": str(source)})
    if not images:
        raise ValueError(f"{folder}: brak podfolderów 00..NN z POSCAR/CONTCAR")
    return {"images": images}


def build_images(request: dict) -> dict:
    from ase import Atoms
    from ase.constraints import FixAtoms

    images = []
    for positions in request["images"]:
        atoms = Atoms(request["symbols"], positions=positions, cell=request["cell"], pbc=True)
        if request.get("fixed"):
            atoms.set_constraint(FixAtoms(indices=request["fixed"]))
        images.append(atoms)
    if len(images) < 3:
        raise ValueError("potrzebne co najmniej 3 obrazy (z końcami)")
    if request.get("idpp"):
        from ase.mep import NEB
        from ase.optimize import MDMin

        NEB(images).idpp_interpolate(traj=None, log=None, fmax=float(request.get("fmax", 0.1)), optimizer=MDMin,
                                     mic=True, steps=int(request.get("steps", 200)))
    if request.get("out"):
        from ase.io import write

        out = Path(request["out"])
        if out.exists() and any(out.iterdir()):
            raise FileExistsError(f"{out} nie jest pusty")
        for index, atoms in enumerate(images):
            atoms.set_constraint()
            atoms.wrap()
            (out / f"{index:02d}").mkdir(parents=True)
            write(str(out / f"{index:02d}" / "POSCAR"), atoms, format="vasp", direct=True, sort=False)
        if request.get("provenance"):
            (out / "neb_images.json").write_text(json.dumps(request["provenance"], indent=2, ensure_ascii=False),
                                                 encoding="utf-8")
    return {"images": [image.get_positions().tolist() for image in images]}


def main() -> int:
    if len(sys.argv) != 2:
        print(json.dumps({"error": "usage: neb_images.py <request.json>"}))
        return 2
    try:
        with open(sys.argv[1], encoding="utf-8") as handle:
            request = json.load(handle)
        result = read_images(Path(request["folder"])) if request.get("op") == "read" else build_images(request)
    except Exception as error:  # noqa: BLE001 - the bridge reports any failure as JSON
        print(json.dumps({"error": f"{type(error).__name__}: {error}"}, ensure_ascii=False))
        return 1
    print(json.dumps(result))
    return 0


if __name__ == "__main__":
    sys.exit(main())
