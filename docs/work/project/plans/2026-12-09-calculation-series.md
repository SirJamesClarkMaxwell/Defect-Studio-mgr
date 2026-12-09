# Serie obliczeń: generatory, uruchamianie, panel (zadania 127-128)

Zlecone 2026-12-09: KPOINTS, EOS, CCD, SnB, podmiana atomu w defekcie, zbieżność AEXX, dyfuzja; ogólne
`run_computations` do całych serii; od razu panele z wynikami.

## Decyzje użytkownika (2026-12-09)

- Uruchamianie: oba warianty. Każdy punkt ma własny `run_computations`; w katalogu serii `submit_all.sh` (sbatch/qsub
  każdego punktu, pomija skończone) i `run_series` (jedno zadanie, punkty po kolei, pomija skończone - restart bezpieczny).
- Folder punktu płasko: `INCAR, KPOINTS, POSCAR, POTCAR, run_computations` (bez `vasp_input/`).
- Wyniki: od razu panel w aplikacji (wykresy), nie tylko TSV.
- Podmiana atomu: osobno pozycje i pierwiastki; opcjonalnie SnB i stany spinowe (singlet, dublet, tryplet, kwartet...).
- Typy INCAR (126): HSE = ALGO Normal + PRECFOCK Fast/Normal; EOS = ISIF 2; stała sieciowa = ISIF 3; fonony ISYM 2.

## Układ serii (wspólny)

```
<seria>/series.json      kind, parameter, unit, points [{name, value, ...}], source, params, created
<seria>/submit_all.sh    każdy punkt osobno
<seria>/run_series       jedno zadanie, po kolei
<seria>/<punkt>/{INCAR,KPOINTS,POSCAR,POTCAR,run_computations}
```

Punkt skończony = OUTCAR zawiera "General timing and accounting". Profil serwera jak w zadaniu 118
(`install/users/default/scripts/servers/<serwer>.yaml` + `.job.tmpl`, gitignored).

## 127 - generatory (scripts/library, formularze w panelu Skrypty, kategoria "Serie")

| Skrypt | Punkty | Biblioteka |
|---|---|---|
| `series_kpoints.py` | siatki z listy ("2x2x1 3x3x1") lub z odstępów k (reguła KSPACING), bez duplikatów | puntukas `Kpoints` |
| `series_eos.py` | x = L/L0 z [min, max], zawsze z x = 1; ISIF 2, punkt pojedynczy lub relaksacja jonów | puntukas `VaspInput` |
| `series_aexx.py` | lista AEXX; HSE: LHFCALC, HFSCREEN 0.2, ALGO Normal, PRECFOCK Fast/Normal | puntukas |
| `series_substitution.py` | pierwiastki × stany spinowe (× zniekształcenia SnB) | puntukas, `PotcarLibrary`, shakenbreak `distort`/`rattle` |
| `series_supercell.py` | rozmiary NxMxK komórki źródłowej (bulk); opcjonalnie defekt (wakancja / podmiana) w replice najbliżej środka, `<rozmiar>/bulk` + `<rozmiar>/defect`; siatka k / powtórzenia | puntukas, ase `sort` |
| `snb_generate.py` | istniejący; dopisane `series.json` i skrypty serii | - |
| CCD (`ccd_inputs.py`), NEB (`job_neb.py`) | istniejące; CCD ma własny łańcuch WAVECAR, NEB to jedno obliczenie | - |

## 128 - panel "Serie"

Folder serii (series.json) → tabela punktów ze stanem (brak / skończony / błąd) i wynikami; "Zbierz" uruchamia
`series_collect.py` (JobSystem) → `series_results.json` + TSV. Wykresy wg rodzaju: KPOINTS ΔE/atom vs liczba punktów k
z tolerancją; EOS E(V) + krzywe BB/RV (puntukas `fit_equation_of_state`), V0, a0, B0; AEXX przerwa vs AEXX z
docelową przerwą; superkomórka E_defekt - E_bulk vs liczba atomów (zlecone 2026-12-09); podmiana / SnB energie względne, najniższa wyróżniona.

## 129 - komórki z bulku (po 128; decyzje 2026-12-09)

- Zgłoszony „błąd w generacji komórek” = brakująca funkcja, nie awaria.
- Panel `Komórka`: przyciski „Prymitywna” / „Konwencjonalna” (puntukas `symmetry` `primitive_atoms` /
  `standardized_atoms`, spglib) - wynik w nowym oknie, oryginał bez zmian; do fononów i embeddingu.
- Edytor bazy atomowej: tabela atomów bazy (pierwiastek + współrzędne ułamkowe) wybranej komórki, edycja/dodawanie/
  usuwanie, potem powtarzanie do superkomórki.
- Doprecyzowanie (2026-12-09): baza = tabela wierszy {pierwiastek, przesunięcie ułamkowe, podsieć P/I/F/C} dla
  każdego atomu bazy, np. diament = C (0,0,0) fcc + C (1/4,1/4,1/4) fcc; „łatwiejsze niż określanie symetrii całego
  kryształu”. Dziś panel `Komórka` → „Dodaj podsieć” robi jeden taki wiersz naraz (`AddSublattice`); edytor bazy =
  lista tych wierszy z podglądem i jednym „Zbuduj” (jedno cofnięcie), zapisywana z projektem.
