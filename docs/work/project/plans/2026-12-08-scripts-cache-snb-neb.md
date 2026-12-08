# Plan 2026-12-08: cache plików objętościowych, profilowanie, biblioteka skryptów, ShakeNBreak, NEB

Status: **propozycja**, nic nie zaczęte. Kolejność od użytkownika (2026-12-08): najpierw task 114 (okno Fonony),
potem cache WAVECAR/CHGCAR/CHG i profilowanie, dalej skrypty; SnB i dyfuzja = research + propozycja (niżej).
Research w sieci: sonnet 2026-12-08, oznaczenia [W] zweryfikowane / [K] z wiedzy - sprawdzić przy implementacji.

## 1. Cache wycinków WAVECAR / CHGCAR / CHG

Stan (przegląd kodu 2026-12-08):
- `puntukas_tools2` (Vendor): `Wavecar.from_file` + `coefficients(spin, kpoint, band)` czyta **tylko żądane pasma**
  (pread na rekordach, `_FortranSource.read_bands`), `wavefunction()` → `PlaneWaveField`, `from_hdf5` (vaspwave.h5).
  `VolumetricFile.write()` zapisuje plik w formacie CHGCAR. **Brak zapisu wycinka funkcji falowej** (npz/h5/cube) i
  brak cache na dysku (LazySource trzyma dane tylko w pamięci procesu).
- DefectStudio: `scripts/python/examples/vasp_orbital_grid_load.py` - każde wywołanie = zimny subprocess, odczyt
  WAVECAR, FFT do siatki, tymczasowy `.bin`; `vasp_density_grid_load.py` - pełny parse tekstowego CHGCAR za każdym
  razem (`puntukas.vasp.Chgcar`). C++: `VaspOrbitalGridBridge/Job`, `VaspDensityGridBridge/Job`,
  `ElectronicStructurePanel`, `SceneDensityLoader`. pymatgen `Wavecar`/`Chgcar` nieużywane.

Propozycja:
- C0: plik cache = siatka w przestrzeni rzeczywistej (float32) + meta (komórka, wymiary, spin/k/pasmo, energia,
  obsadzenie) + sygnatura źródła (ścieżka, rozmiar, mtime). Format: `.npz` (bez nowej zależności; h5py jest
  opcjonalne w puntukas). Hook w obu `*_grid_load.py`: trafienie w cache → odczyt `.npz`, bez WAVECAR i FFT;
  pudło → policz i zapisz. Siatka gęstości: to samo dla CHGCAR/CHG (komponent total/magnetyzacja).
- C1: „Zapisz pasma…” w panelu struktury elektronowej: zakres pasm × k × spin w jednym przebiegu (jeden odczyt
  nagłówka WAVECAR, pread kolejnych pasm), postęp przez JobSystem.
- C2 (opcjonalnie): przerzedzona siatka do podglądu (np. co 2. punkt) + pełna na żądanie.
- Do decyzji: **gdzie cache** - folder obliczeń jest tylko do odczytu (praca magisterska, P:, O:), więc
  `<projekt>/cache/volumetric/` (jak wyniki pochodne fononów) albo globalny cache użytkownika.
- Uwaga: subprocess startuje „na zimno” (`DS_PYTHON_CAPI_AVAILABLE=0`), więc część czasu to sam `import`; zmierzyć
  przed i po.

## 2. Profilowanie

- Tracy jest zintegrowany (`premake5.lua` ~214-230 i ~584-593: `TRACY_ENABLE`, `TRACY_ON_DEMAND`, wszystkie
  konfiguracje), `FrameMark` w `Application.cpp`, strefy w Bootstrap/JobSystem/EventBus. Uruchomienie:
  `scripts/Windows/RunWithTracy.bat` / `scripts/python/run_with_tracy.py`.
- **Zero stref w `Presentation/Panels`, `Domain`, `IO`, `ScientificRuntime`** - panele są dla profilera niewidoczne.
- Plan: (1) `ZoneScopedN` w `Render()` każdego panelu + główne `draw*` paneli Fonony / Struktura elektronowa /
  renderer + mosty Pythona (czas subprocessu); (2) jeden pomiar w Release na typowym projekcie (hBN, fonony
  wczytane) - ranking stref po udziale w czasie klatki; (3) poprawiać tylko to, co ma >5 % klatki; (4) osobno
  czas wczytania projektu i start subprocessu (`import` puntukas/pymatgen). Skill `perf-measure` do planu pomiaru.

## 3. Biblioteka skryptów, kompozytor, builder, mały edytor

Cel użytkownika: część rzeczy powtarza się regularnie → jeden ogólny skrypt z parametrami, uruchamiany z UI na
wskazanym folderze (np. PPM na folderze w Project Tree → „Uruchom skrypt…”); builder = wizualne składanie skryptu z
klocków, potem edycja w oknie i uruchomienie; biblioteka skryptów `job` i `run_computations` zależnych od serwera
i funkcji.

Co już jest (do wykorzystania, nie pisać od zera):
- `ScriptRunner` / `PythonScriptJob` (~30 mostów subprocess, JSON na stdout), `InteractiveProcess`, `TerminalPanel`,
  `CalculatorConsolePanel` (ipython), `TextEditorPanel` (jeden plik, bez podświetlania), `Vendor/ImGuiColorTextEdit`
  (ma `Language::Python()` - niewykorzystany).
- Generator folderów zadań (113d): `ServerJob.cpp` + `server_job.py` kopiuje szablony użytkownika z
  `install/users/default/scripts/server_templates/` (gitignored, zasoby użytkownika - nigdy w repo) + `job.json`.
- Plan `2026-10-20-python-session-and-scripts.md` (P0-P4, pytania §7 bez odpowiedzi): sesja Pythona ze zmiennymi,
  skrypty z szablonu w edytorze, debugger VS Code, `ds` API tylko do odczytu.

Propozycja etapów:
- S0 **Biblioteka skryptów**: katalog `install/users/<u>/scripts/library/` (zasoby użytkownika, gitignored) +
  przykłady w repo; każdy skrypt ma nagłówek-manifest (YAML w docstringu): nazwa, opis, parametry (typ, domyślna,
  `folder`/`plik`/`liczba`/`wybór`), na czym działa (folder obliczenia VASP, folder defektu, projekt), wynik
  (pliki/TSV/rycina). Panel „Skrypty”: lista, formularz parametrów generowany z manifestu, „Uruchom na folderze”
  (subprocess przez `PythonScriptJob`, postęp, log, wynik obok w projekcie - nigdy w folderze źródłowym).
- S1 **Mały edytor kodu**: `ImGuiColorTextEdit` z podświetlaniem Pythona w `TextEditorPanel` (zakładki plików,
  ostrzeżenie o niezapisanych zmianach, F5 = uruchom z parametrami z manifestu). Bez LSP na start.
- S2 **Biblioteka `job` / `run_computations`**: szablony per serwer (profil serwera: nazwa, scheduler SLURM/PBS,
  partycja, moduły, ścieżki) × funkcja (relaksacja, fonony FD, HR/embedding, CCD, SnB, NEB). Generator 113d
  rozszerzony o wybór profilu i funkcji; dalej **bez wysyłania zadań** z aplikacji.
- S3 **Builder (wizualny)**: lista kroków (klocki = funkcje z biblioteki: „wczytaj strukturę”, „wygeneruj
  dystorsje”, „zapisz folder zadania”, „zbierz energie”, „rycina”), parametry w formularzu, wynik = zwykły skrypt
  Pythona otwierany w edytorze S1 (builder generuje kod, nie jest osobnym interpreterem). Najpierw liniowa lista
  kroków; graf węzłów dopiero, gdy lista nie wystarczy.
- Pytania do użytkownika przed S0: które powtarzalne czynności najpierw (3-5 przykładów); gdzie biblioteka
  (użytkownik vs projekt); czy builder ma generować kod (propozycja) czy wykonywać kroki bez kodu.

## 4. ShakeNBreak (szukanie struktury stanu podstawowego defektu)

Fakty: ShakeNBreak 3.4.4 (2026-02, MIT, Python ≥ 3.10, `pip install shakenbreak`, twarda zależność `doped`) [W].
CLI `snb-generate/-generate-all/-parse/-analyse/-plot/-regenerate/-groundstate`, API Pythona [W]. Układ:
`<defekt>_<q>/{Unperturbed, Rattled, Bond_Distortion_-30.0%, …}/` + `distortion_metadata.json` [W]. `snb-parse` →
YAML energii, `snb-analyse` → CSV z podobieństwem struktur [W]. `snb-run` **sam wysyła zadania** (SGE/`sbatch`) [W]
- nie używamy; bierzemy generację i parsowanie, szablon SLURM kopiuje nasz generator.

Etapy:
- N0 odczyt: skan `<defekt>_<q>/…`, energie z OSZICAR/OUTCAR (parser aplikacji), wykres E(dystorsja) z ΔE względem
  Unperturbed [meV], znacznik „obniża energię” (próg np. 1 meV), podgląd 3D Unperturbed vs najlepsza
  (`StructureComparison`).
- N1 generator (zależność opcjonalna, wykrywana w runtime; brak = przycisk wyłączony z powodem): zrelaksowany defekt
  + bulk, ładunki, lista dystorsji, rattle; INCAR/KPOINTS/POTCAR z naszego potoku (puntukas), szablon serwera do
  każdego podfolderu.
- N2 `regenerate` dla innych ładunków, `groundstate` → CONTCAR najlepszej do **nowego** katalogu → relaksacja /
  energetyka.
- N3 wiele defektów, polarony, tabela zbiorcza.
- Pułapki: identyczne INCAR/KPOINTS/ENCUT/POTCAR we wszystkich dystorsjach; nie porównywać energii z różnym ISPIN;
  energie porównywać w obrębie jednego ładunku (FNV dopiero na stanie podstawowym).

## 5. Dyfuzja defektów (NEB / CI-NEB)

Fakty: VTST (`ICHAIN=0`, `IMAGES`, `SPRING=-5`, `LCLIMB`; najpierw zwykły NEB, potem CI) [W częściowo];
`IBRION=3`, `POTIM=0`, `IOPT` [K]. `pymatgen-analysis-diffusion` 2026.9 (BSD) [W]: `IDPPSolver`, `NEBPathfinder`,
`NEBAnalysis.from_dir` [K]. ASE `NEB.interpolate('idpp', mic=True)` [K]. D = a² ν exp(−E_a/kT), ν stała lub Vineyard
z fononów końców i siodła [K].

Etapy:
- D0 odczyt: foldery `00..NN`, energie obrazów, profil E(obraz/współrzędna reakcji), bariera w przód/wstecz, tabela,
  animacja obrazów w 3D (istniejący odtwarzacz drgań/trajektorii).
- D1 generator: dwa zrelaksowane końce z projektu → IDPP (ASE albo pymatgen-diffusion) → `00..NN` przez puntukas +
  szablon NEB; walidacje: ta sama liczba i kolejność atomów (dopasowanie przez `ScipyAssignmentBridge` i permutacja),
  ta sama komórka, przesunięcia z MIC, podgląd interpolacji.
- D1b **ścieżka migracji z krzywej** (po to powstał system ścieżek; odłożone w
  `visualization-and-group-theory/11-deferred.md`: atom, ścieżka, liczba kroków, wrap/unwrap): użytkownik rysuje
  `ScenePath` (Line/Cubic/Arc, węzły przypięte do atomu startowego i miejsca końcowego, snapping istnieje) →
  N obrazów = próbki wzdłuż krzywej, **próbkowanie nie musi być równomierne** (użytkownik 2026-12-08). Tryby:
  (a) równe odstępy długości łuku (`CumulativeLengths` + `SegmentParamAtLength` w `Renderer/Path/PathEvaluator`,
  już są); (b) zagęszczenie wokół wskazanego punktu (np. spodziewane siodło) z suwakiem siły zagęszczenia;
  (c) obraz w każdym węźle krzywej (węzły = obrazy); (d) ręcznie: znaczniki obrazów przeciągane po krzywej, lista
  parametrów zapisana w projekcie. Uwaga [K, sprawdzić]: NEB ze stałą sprężyną dąży do równych odstępów, więc
  nierówny rozkład startowy się rozjedzie - przy (b)/(d) pokazać ostrzeżenie albo zaproponować sprężyny zależne od
  energii (ASE ma listę `k`; czy VTST ma odpowiednik - sprawdzić). → atom migrujący na próbce, pozostałe atomy liniowo między końcami (opcja:
  IDPP dla reszty przy zamrożonym atomie migrującym). Kilka krzywych = ruch skoordynowany (wymiana, split
  interstitial). Pozycje nieowinięte wzdłuż krzywej (ciągły podgląd), owinięte w POSCAR. Podgląd obrazów jako
  „duchy” wzdłuż krzywej + ostrzeżenie, gdy obraz zbliża się do innego atomu (< ~0.7 sumy promieni kowalencyjnych).
  Zaleta wobec liniowej/IDPP: można ominąć atom albo przeprowadzić ścieżkę przez wybrane miejsce pośrednie.
  Krzywa zapisana w projekcie (scene_objects) = odtwarzalne źródło obrazów.
- D2 CI-NEB jako kontynuacja w **nowym** katalogu (CONTCAR poprzedniego, `LCLIMB=.TRUE.`), ostrzeżenie o nierównych
  odstępach obrazów.
- D3 Arrhenius D(T), ν z modułu fononów (Vineyard), eksport TSV/Origin; dla q ≠ 0 FNV dla końców i siodła osobno.
- Pułapki: końce zrelaksowane tymi samymi ustawieniami co obrazy; spójne ISPIN/MAGMOM; ISYM=0; liczba rdzeni
  wielokrotnością IMAGES; za mało obrazów gubi siodło - ostateczna bariera z CI-NEB.

Źródła: shakenbreak.readthedocs.io (Generation, Analysis, Tips), pypi.org/project/shakenbreak,
pypi.org/project/pymatgen-analysis-diffusion, github.com/materialsvirtuallab/pymatgen-analysis-diffusion,
henkelmangroup.github.io/vtsttools/neb.html.
