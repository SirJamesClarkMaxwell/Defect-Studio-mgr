"""
---
name: ShakeNBreak - generuj zniekształcenia
description: Zniekształcenia wiązań ShakeNBreak (Distortions.from_structures) dla struktury defektu z wybranego obliczenia; układ <defekt>_<q>/{Unperturbed, Rattled, Bond_Distortion_x%}/ z INCAR/KPOINTS/POTCAR obliczenia źródłowego (te same ustawienia wszędzie), NELECT z ładunku, run_computations w każdym, w folderze serii submit_all.sh i run_series. Nic nie wysyła (bez snb-run).
category: ShakeNBreak
target: folder
params:
  - {name: server, type: server, label: "Serwer"}
  - {name: bulk, type: folder, default: "", label: "Obliczenie bulk (POSCAR/CONTCAR)"}
  - {name: charges, type: string, default: "", label: "Ładunki (puste = z ShakeNBreak), np. -1 0 1"}
  - {name: distortions, type: string, default: "", label: "Zniekształcenia (puste = domyślne), np. -0.3 0.2"}
  - {name: stdev, type: float, default: 0.0, min: 0.0, max: 0.5, label: "Rattle stdev [Å] (0 = domyślne)"}
  - {name: name, type: string, default: "snb", label: "Nazwa folderu"}
  - {name: nodes, type: int, default: 0, min: 0, max: 64, label: "Węzły (0 = z profilu)"}
  - {name: walltime, type: string, default: "", label: "Czas (pusty = z profilu)"}
outputs: [job folder]
---
Wymaga pakietu shakenbreak w środowisku Pythona aplikacji (aplikacja go nie instaluje).
"""
import argparse
import shutil
import sys
from pathlib import Path

from _jobs import add_common_arguments, load_profile, new_job_dir, set_incar_tag, write_provenance
from _series import read_markers, write_markers, write_series


def structure_file(directory: Path) -> Path:
    contcar = directory / "CONTCAR"
    return contcar if contcar.is_file() and contcar.stat().st_size > 0 else directory / "POSCAR"


def run_entries(structures: dict) -> dict:
    """{'Unperturbed': s, 'distortions': {'Bond_Distortion_-30.0%': s, 'Rattled': s}} or flat -> {folder: s}."""
    flat = {}
    for key, value in structures.items():
        if isinstance(value, dict):
            flat.update(value)
        else:
            flat[key] = value
    return flat


def to_atoms(structure, species_order: list):
    """pymatgen Structure -> puntukas Atoms, sites grouped in the source POSCAR's species order so the copied
    POTCAR stays valid."""
    from puntukas.core import Atoms

    sites = sorted(structure.sites, key=lambda site: species_order.index(site.specie.symbol)
                   if site.specie.symbol in species_order else len(species_order))
    return Atoms(symbols=[site.specie.symbol for site in sites], positions=[site.coords for site in sites],
                 cell=structure.lattice.matrix)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate ShakeNBreak distortions as job folders.")
    add_common_arguments(parser)
    parser.add_argument("--bulk", type=Path, required=True)
    parser.add_argument("--charges", default="")
    parser.add_argument("--distortions", default="")
    parser.add_argument("--stdev", type=float, default=0.0)
    args = parser.parse_args()

    try:
        from shakenbreak.input import Distortions
    except ImportError:
        print("Brak pakietu shakenbreak w środowisku Pythona aplikacji: zainstaluj go (pip install shakenbreak) "
              "i uruchom ponownie. Aplikacja go nie instaluje.", file=sys.stderr)
        return 3
    from pymatgen.core import Structure
    from puntukas.core import Atoms
    from puntukas.vasp import VaspInput

    profile = load_profile(args.server)
    defect = Structure.from_file(str(structure_file(args.target)))
    bulk = Structure.from_file(str(structure_file(args.bulk)))
    options = {}
    if args.distortions.strip():
        options["bond_distortions"] = [float(value) for value in args.distortions.split()]
    if args.stdev > 0:
        options["stdev"] = args.stdev
    try:
        distorted, metadata = Distortions.from_structures(defect, bulk=bulk, **options).apply_distortions()
    except ValueError as error:
        print(f"ShakeNBreak nie rozpoznał defektu (struktura obliczenia vs bulk): {error}", file=sys.stderr)
        return 2

    wanted = {int(value) for value in args.charges.split()} if args.charges.strip() else None
    has_potcar = (args.target / "POTCAR").is_file()
    charged = {int(c) for entry in distorted.values() for c in entry["charges"] if wanted is None or int(c) in wanted}
    if not has_potcar and charged - {0}:
        print(f"Brak POTCAR w {args.target}: NELECT dla ładunków {sorted(charged - {0})} nie da się policzyć. "
              "Dodaj POTCAR albo ogranicz ładunki do 0.", file=sys.stderr)
        return 2
    source_species = list(dict.fromkeys(Atoms.from_file(structure_file(args.target)).symbols))
    job = new_job_dir(args.out, args.name or "snb")
    points, missing = [], set(wanted or ())
    markers = {**read_markers(args.target), "typ": "defect_relax_pbe"}
    for defect_name, entry in distorted.items():
        for charge, charge_entry in entry["charges"].items():
            charge = int(charge)
            if wanted is not None and charge not in wanted:
                continue
            missing.discard(charge)
            for run_name, structure in run_entries(charge_entry["structures"]).items():
                run_dir = job / f"{defect_name}_{charge:+d}".replace("+0", "0") / run_name
                calc = VaspInput.from_directory(str(args.target), strict=False)
                calc.atoms = to_atoms(structure, source_species)
                if has_potcar:
                    calc.set_tot_charge(charge)
                for tag, value in {"IBRION": 2, "NSW": 300, "ISIF": 2, "EDIFFG": -0.01}.items():
                    set_incar_tag(calc.incar, tag, value)
                calc.write_input(str(run_dir), potcar=False, comments=False)
                if has_potcar:
                    shutil.copy2(args.target / "POTCAR", run_dir / "POTCAR")
                write_markers(run_dir, markers)
                points.append({"name": run_dir.relative_to(job).as_posix(), "value": run_name, "defect": defect_name,
                               "charge": charge, "distortion": run_name})
    import json
    (job / "distortion_metadata.json").write_text(json.dumps(metadata, indent=2, default=str), encoding="utf-8")
    write_provenance(job, "snb_generate.py", vars(args), [args.target, args.bulk], profile)
    write_series(job, kind="snb", parameter="zniekształcenie", unit="", points=points, profile=profile,
                 job_prefix="snb", script="snb_generate.py", params=vars(args), sources=[args.target, args.bulk],
                 nodes=args.nodes or None, walltime=args.walltime or None)
    if missing:
        print(f"uwaga: ShakeNBreak nie wygenerował ładunków {sorted(missing)}", file=sys.stderr)
    print(f"Zapisano {job}: {len(points)} obliczeń. Prześlij folder na {profile['name']} i uruchom bash submit_all.sh "
          "(każde osobno) albo run_series (po kolei); bez snb-run.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
