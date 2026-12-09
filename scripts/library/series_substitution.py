"""
---
name: Seria - podmiana atomu w defekcie
description: Podmiana atomów na wskazanych pozycjach na kolejne pierwiastki, osobno dla każdego stanu spinowego (NUPDOWN), opcjonalnie ze zniekształceniami ShakeNBreak wokół podmienionego miejsca. Struktura z obliczenia źródłowego (CONTCAR), INCAR/KPOINTS bez zmian poza spinem, POTCAR - nowe pierwiastki z biblioteki POTCAR, reszta jak w źródle. Nic nie wysyła.
category: Serie
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: sites, type: string, default: "", label: "Pozycje: numery atomów od 1 (jak w VESTA) albo symbol (wszystkie atomy pierwiastka)"}
  - {name: elements, type: string, default: "", label: "Pierwiastki, np. Si Ge Sn"}
  - {name: spins, type: string, default: "", label: "Stany spinowe, np. singlet triplet (puste = bez NUPDOWN)"}
  - {name: snb, type: bool, default: false, label: "Zniekształcenia ShakeNBreak"}
  - {name: snb_distortions, type: string, default: "-0.6 -0.4 -0.2 0.2 0.4 0.6", label: "Zniekształcenia wiązań (ułamki)"}
  - {name: snb_neighbours, type: int, default: 2, min: 1, max: 12, label: "Liczba zniekształcanych sąsiadów"}
  - {name: potcar_dir, type: folder, default: "", label: "Biblioteka POTCAR (puste = PUNTUKAS_VASP_PP_PATH / VASP_PP_PATH)"}
  - {name: xc, type: choice, default: "PBE", choices: ["PBE", "LDA", "PW91"], label: "POTCAR: funkcjonał"}
  - {name: name, type: string, default: "substitution", label: "Nazwa folderu serii"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [series]
---
Punkty: <pierwiastek>[/<spin>][/<zniekształcenie>]. Wszystkie wskazane pozycje dostają ten sam pierwiastek (różne
pierwiastki na różnych pozycjach = dwa przebiegi). Stany: singlet 0, dublet 1, tryplet 2, kwartet 3, kwintet 4, sekstet 5
(NUPDOWN, ISPIN 2) albo liczba. Ładunek źródła (NELECT względem POTCAR) zostaje zachowany. MAGMOM jest usuwany
(kolejność atomów zmienia się przy grupowaniu pierwiastków). SnB: shakenbreak `distort` wokół pierwszej pozycji +
`rattle` (jak Unperturbed / Rattled / Bond_Distortion_x% w ShakeNBreak).
"""
import argparse
import os
import sys
from pathlib import Path

from _jobs import add_common_arguments, load_profile, new_job_dir, set_incar_tag
from _series import load_source, read_markers, summary, write_point, write_series

SPIN_STATES = {"singlet": 0, "doublet": 1, "dublet": 1, "triplet": 2, "tryplet": 2, "quartet": 3, "kwartet": 3,
               "quintet": 4, "kwintet": 4, "sextet": 5, "sekstet": 5}
SPIN_ADDONS = {"singlet", "doublet", "triplet"}  # addon ids in calc_types.yaml; others = multiplet
SPIN_NAMES = {0: "singlet", 1: "doublet", 2: "triplet", 3: "quartet", 4: "quintet", 5: "sextet"}


def parse_sites(text: str, symbols: list) -> list:
    sites = []
    for word in text.split():
        if word.isdigit():
            index = int(word) - 1
            if not 0 <= index < len(symbols):
                raise ValueError(f"pozycja {word} poza zakresem 1..{len(symbols)}")
            sites.append(index)
        else:
            matches = [i for i, symbol in enumerate(symbols) if symbol == word]
            if not matches:
                raise ValueError(f"brak atomów {word} w strukturze")
            sites.extend(matches)
    return sorted(set(sites))


def parse_spins(text: str) -> list:
    """[(folder name or None, NUPDOWN or None)]; empty text = one variant without NUPDOWN."""
    spins = []
    for word in text.split():
        nupdown = int(word) if word.lstrip("-").isdigit() else SPIN_STATES.get(word.lower())
        if nupdown is None:
            raise ValueError(f"nieznany stan spinowy '{word}' (singlet, doublet, triplet, quartet, ... albo liczba)")
        spins.append((SPIN_NAMES.get(nupdown, f"nupdown_{nupdown}"), nupdown))
    return spins or [(None, None)]


def snb_structures(atoms, site: int, distortions: list, neighbours: int) -> dict:
    """{folder: ase Atoms}: Unperturbed, Rattled and Bond_Distortion_x% around `site` (shakenbreak)."""
    from pymatgen.io.ase import AseAtomsAdaptor
    from shakenbreak.distortions import distort, rattle

    structure = AseAtomsAdaptor.get_structure(atoms)
    result = {"Unperturbed": structure, "Rattled": rattle(structure)}
    for value in distortions:
        if abs(value) < 1e-9:
            continue
        distorted = distort(structure, num_nearest_neighbours=neighbours, distortion_factor=1 + value, site_index=site)
        result[f"Bond_Distortion_{value * 100:.1f}%"] = rattle(distorted["distorted_structure"])
    return {name: AseAtomsAdaptor.get_atoms(s) for name, s in result.items()}


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate atom-substitution variants of a defect.")
    add_common_arguments(parser)
    parser.add_argument("--sites", default="")
    parser.add_argument("--elements", default="")
    parser.add_argument("--spins", default="")
    parser.add_argument("--snb", action="store_true")
    parser.add_argument("--snb_distortions", default="-0.6 -0.4 -0.2 0.2 0.4 0.6")
    parser.add_argument("--snb_neighbours", type=int, default=2)
    parser.add_argument("--potcar_dir", default="")
    parser.add_argument("--xc", default="PBE")
    args = parser.parse_args()

    from puntukas.vasp import PotcarLibrary

    source = load_source(args.target)
    symbols = [str(symbol) for symbol in source.atoms.symbols]
    try:
        sites = parse_sites(args.sites, symbols)
        spins = parse_spins(args.spins)
    except ValueError as error:
        print(error, file=sys.stderr)
        return 2
    elements = args.elements.split()
    if not sites or not elements:
        print("Podaj pozycje i pierwiastki.", file=sys.stderr)
        return 2
    if args.snb:
        try:
            import shakenbreak  # noqa: F401
        except ImportError:
            print("Brak pakietu shakenbreak w środowisku Pythona aplikacji (pip install shakenbreak).", file=sys.stderr)
            return 3

    charge = source.tot_charge() if source.potcars else 0.0
    source_potcars = dict(source.potcars)
    if args.potcar_dir:
        os.environ["PUNTUKAS_VASP_PP_PATH"] = args.potcar_dir
    new_species = sorted({element for element in elements if element not in source_potcars})
    library_potcars = PotcarLibrary.discover().load(new_species, xc=args.xc) if new_species else {}
    if "MAGMOM" in source.incar:
        print("uwaga: MAGMOM usunięty (kolejność atomów się zmienia); ustaw go ponownie, jeśli potrzebny", file=sys.stderr)
    if any(tag in source.incar for tag in ("FERWE", "FERDO")):
        print("uwaga: FERWE/FERDO ze źródła - liczba elektronów zmienia się z pierwiastkiem, popraw obsadzenia "
              "w każdym punkcie", file=sys.stderr)
    if any(tag in source.incar for tag in ("LDAUU", "LDAUL", "LDAUJ")):
        print("uwaga: LDAU* są per pierwiastek - sprawdź je po podmianie", file=sys.stderr)

    profile = load_profile(args.server)
    series = new_job_dir(args.out, args.name or "substitution")
    markers = read_markers(args.target)
    distortions = [float(value) for value in args.snb_distortions.split()]
    points = []
    for element in elements:
        substituted = source.atoms.to_ase()
        for site in sites:
            substituted[site].symbol = element
        geometries = snb_structures(substituted, sites[0], distortions, args.snb_neighbours) if args.snb else {None: substituted}
        for spin_name, nupdown in spins:
            for geometry_name, geometry in geometries.items():
                name = "/".join(part for part in (element, spin_name, geometry_name) if part)
                calc = source.copy()
                calc.atoms = geometry
                set_incar_tag(calc.incar, "MAGMOM", None)
                if nupdown is not None:
                    set_incar_tag(calc.incar, "ISPIN", 2)
                    set_incar_tag(calc.incar, "NUPDOWN", nupdown)
                species = dict.fromkeys(str(symbol) for symbol in calc.atoms.symbols)
                calc.potcars = {symbol: source_potcars.get(symbol) or library_potcars[symbol] for symbol in species}
                if "NELECT" in source.incar:
                    calc.set_tot_charge(charge)
                point_markers = dict(markers)
                if spin_name:  # spin addon of calc_types.yaml replaces any spin addon of the source
                    addon = spin_name if spin_name in SPIN_ADDONS else "multiplet"
                    kept = [a.strip() for a in markers.get("dodatki", "").split(",") if a.strip() and a.strip() not in SPIN_ADDONS | {"multiplet"}]
                    point_markers["dodatki"] = ", ".join(kept + [addon])
                write_point(calc, series / name, None, point_markers)
                points.append({"name": name, "value": element, "element": element, "spin": spin_name or "",
                               "nupdown": nupdown, "distortion": geometry_name or ""})

    write_series(series, kind="substitution", parameter="pierwiastek", unit="", points=points, profile=profile,
                 job_prefix=args.target.name + "-sub", script="series_substitution.py", params=vars(args),
                 sources=[args.target], nodes=args.nodes or None, walltime=args.walltime or None)
    print(summary(series, points, profile))
    return 0


if __name__ == "__main__":
    sys.exit(main())
