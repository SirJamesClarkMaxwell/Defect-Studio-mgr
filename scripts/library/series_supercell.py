"""
---
name: Seria - zbieżność względem superkomórki
description: Superkomórki obliczenia źródłowego (bulk) o kolejnych rozmiarach, opcjonalnie z defektem (wakancja albo podmiana) w replice atomu najbliżej środka - do zbieżności energii defektu względem wielkości komórki. Siatka k dzielona przez powtórzenia (ta sama gęstość). Każdy punkt ma run_computations, seria submit_all.sh i run_series. Nic nie wysyła.
category: Serie
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: sizes, type: string, default: "2x2x2 3x3x3 4x4x4", label: "Rozmiary (powtórzenia komórki źródłowej), np. 4x4x1 5x5x1 6x6x1"}
  - {name: defect_site, type: int, default: 0, min: 0, max: 10000, label: "Defekt: numer atomu komórki źródłowej od 1 (0 = tylko bulk)"}
  - {name: defect_element, type: string, default: "Va", label: "Defekt: pierwiastek podmiany albo Va (wakancja)"}
  - {name: charge, type: float, default: 0.0, min: -6.0, max: 6.0, label: "Ładunek defektu (NELECT względem POTCAR)"}
  - {name: bulk, type: bool, default: true, label: "Też bulk w każdym rozmiarze (do E_f)"}
  - {name: potcar_dir, type: folder, default: "", label: "Biblioteka POTCAR dla nowego pierwiastka (puste = PUNTUKAS_VASP_PP_PATH / VASP_PP_PATH)"}
  - {name: xc, type: choice, default: "PBE", choices: ["PBE", "LDA", "PW91"], label: "POTCAR: funkcjonał"}
  - {name: name, type: string, default: "supercell", label: "Nazwa folderu serii"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [series]
---
Punkty: <rozmiar>/bulk i <rozmiar>/defect (bez defektu: <rozmiar>). Wartość punktu = liczba atomów superkomórki bulku.
INCAR bez zmian poza usuniętym MAGMOM (liczba atomów się zmienia) i NELECT przy ładunku. Atomy grupowane wg pierwiastków
w kolejności źródła. Defekt trafia do repliki wskazanego atomu najbliżej środka superkomórki (oś bez powtórzeń - bez
przesunięcia), więc pozycja defektu jest ta sama we wszystkich rozmiarach.
"""
import argparse
import math
import os
import sys

import numpy as np

from _jobs import add_common_arguments, load_profile, new_job_dir, set_incar_tag
from _series import load_source, read_markers, summary, write_point, write_series

VACANCY = {"va", "vac", "x", ""}


def parse_size(word: str) -> tuple:
    size = tuple(int(n) for n in word.lower().split("x"))
    if len(size) != 3 or min(size) < 1:
        raise ValueError(f"rozmiar '{word}' - potrzebne NxMxK, liczby >= 1")
    return size


def central_replica(fractional: np.ndarray, site: int, size: tuple) -> int:
    """Index (in ase `atoms * size` order: whole copies of the source, j * n + site) of the replica of `site` closest
    to the supercell centre; along an axis that is not repeated the atom keeps its own coordinate."""
    count = len(fractional)
    replicas = int(np.prod(size))
    best, best_distance = site, math.inf
    for j in range(replicas):
        shift = np.array(np.unravel_index(j, size), dtype=float)  # ase tiles i (a) slowest, k (c) fastest
        position = (fractional[site] + shift) / np.array(size)
        target = np.where(np.array(size) > 1, 0.5, position)
        distance = float(np.linalg.norm(position - target))
        if distance < best_distance - 1e-9:
            best, best_distance = j * count + site, distance
    return best


def scaled_grid(kpoints, size: tuple):
    """Same k-point density: N_i -> ceil(N_i / size_i); None when the source KPOINTS is not an automatic grid."""
    if kpoints is None or kpoints.mode not in {"monkhorst", "monkhorst_gamma"}:
        return None
    grid = np.asarray(kpoints.grid, dtype=int)
    copy = kpoints.copy()
    copy.grid = tuple(max(1, math.ceil(n / s)) for n, s in zip(grid, size))
    return copy


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate a supercell-size convergence series.")
    add_common_arguments(parser)
    parser.add_argument("--sizes", default="2x2x2 3x3x3 4x4x4")
    parser.add_argument("--defect_site", type=int, default=0)
    parser.add_argument("--defect_element", default="Va")
    parser.add_argument("--charge", type=float, default=0.0)
    parser.add_argument("--bulk", action="store_true")
    parser.add_argument("--potcar_dir", default="")
    parser.add_argument("--xc", default="PBE")
    args = parser.parse_args()

    from ase.build import sort as sort_atoms
    from puntukas.vasp import PotcarLibrary

    try:
        sizes = sorted(dict.fromkeys(parse_size(word) for word in args.sizes.split()), key=lambda s: (np.prod(s), s))
    except ValueError as error:
        print(error, file=sys.stderr)
        return 2
    source = load_source(args.target)
    symbols = [str(symbol) for symbol in source.atoms.symbols]
    if not sizes:
        print("Podaj rozmiary superkomórek.", file=sys.stderr)
        return 2
    if not 0 <= args.defect_site <= len(symbols):
        print(f"Atom {args.defect_site} poza zakresem 1..{len(symbols)}.", file=sys.stderr)
        return 2
    defect = args.defect_site > 0
    vacancy = args.defect_element.strip().lower() in VACANCY
    element = None if vacancy else args.defect_element.strip()

    source_potcars = dict(source.potcars) if source.potcars else {}
    if args.potcar_dir:
        os.environ["PUNTUKAS_VASP_PP_PATH"] = args.potcar_dir
    new_species = [element] if defect and element and element not in source_potcars else []
    if defect and args.charge and not source_potcars:
        print("Ładunek wymaga POTCAR w obliczeniu źródłowym (NELECT liczony z ZVAL).", file=sys.stderr)
        return 3
    if "MAGMOM" in source.incar:
        print("uwaga: MAGMOM usunięty (liczba atomów się zmienia); ustaw go ponownie, jeśli potrzebny", file=sys.stderr)
    try:
        library = PotcarLibrary.discover().load(new_species, xc=args.xc) if new_species else {}
    except Exception as error:  # no library configured / element missing in it
        print(f"POTCAR dla {element}: {error} (ustaw potcar_dir albo PUNTUKAS_VASP_PP_PATH)", file=sys.stderr)
        return 3

    species_order = {symbol: index for index, symbol in enumerate(dict.fromkeys(symbols))}
    if element and element not in species_order:
        species_order[element] = len(species_order)
    fractional = np.asarray(source.atoms.scaled_positions, dtype=float)
    profile = load_profile(args.server)
    series = new_job_dir(args.out, args.name or "supercell")
    markers = read_markers(args.target)
    warned_kpoints = False
    points = []
    for size in sizes:
        label = "x".join(str(n) for n in size)
        bulk_atoms = source.atoms.to_ase() * size
        roles = [("bulk", bulk_atoms)] if (args.bulk or not defect) else []
        if defect:
            defect_atoms = bulk_atoms.copy()
            index = central_replica(fractional, args.defect_site - 1, size)
            if vacancy:
                del defect_atoms[index]
            else:
                defect_atoms[index].symbol = element
            roles.append(("defect", defect_atoms))
        for role, atoms in roles:
            name = f"{label}/{role}" if defect else label
            calc = source.copy()
            calc.atoms = sort_atoms(atoms, tags=[species_order[s] for s in atoms.get_chemical_symbols()])
            set_incar_tag(calc.incar, "MAGMOM", None)
            kpoints = scaled_grid(source.kpoints, size)
            if kpoints is not None:
                calc.kpoints = kpoints
            elif not warned_kpoints:
                print("uwaga: KPOINTS źródła nie jest siatką automatyczną - zostaje bez zmian", file=sys.stderr)
                warned_kpoints = True
            present = list(dict.fromkeys(str(s) for s in calc.atoms.symbols))
            if source_potcars or library:
                calc.potcars = {s: source_potcars.get(s) or library[s] for s in present}
                if role == "defect" and (args.charge or "NELECT" in source.incar):
                    calc.set_tot_charge(args.charge)
                write_point(calc, series / name, None, markers)
            else:
                write_point(calc, series / name, args.target, markers)  # POTCAR copied: same species, same order
            points.append({"name": name, "value": len(bulk_atoms), "size": list(size), "role": role,
                           "natoms": len(atoms), "defect": "" if role == "bulk" else (args.defect_element or "Va")})

    write_series(series, kind="supercell", parameter="atomy superkomórki", unit="", points=points, profile=profile,
                 job_prefix=args.target.name + "-sc", script="series_supercell.py", params=vars(args),
                 sources=[args.target], nodes=args.nodes or None, walltime=args.walltime or None)
    print(summary(series, points, profile))
    return 0


if __name__ == "__main__":
    sys.exit(main())
