# Handoff - stan pracy (aktualizowany przy każdym pushu)

## 2026-12-09 - 130 ścieżki w manifeście + Release serii (najnowsze)

Branch `task/130-manifest-paths` (od `task/129-cells-basis` 4f08dbc). Release dla 4f08dbc: aplikacja + testy
zbudowane, 1953 testy przeszły, 0 padło. Debug po 130: 1960, 1955 przechodzi, 5 pominiętych. GUI NIESPRAWDZONE.

- `manifest.yaml`: foldery danych, folder bulku i plik porównania zapisywane względem projektu (inny dysk = bezwzględnie).
  Martwa ścieżka bezwzględna ze starego manifestu jest odnajdywana po przeniesieniu repo (najdłuższa istniejąca
  końcówka pod folderami nad projektem, `RebaseMovedPath`). Zamyka uwagę z BACKLOG „Project manifests keep absolute root paths”.
- Tooltip Zbieżności: „???” to etykieta modów bez irrepu - tekst to mówi.
- Zgłoszenie dla dephonopy (nowy puntukas): `reports/dephonopy-puntukas2-issue.md`.
- Jedna lista kliknięć dla całej serii 108-130: `GUI-CHECKLIST-108-130.md`.

## 2026-12-09 - 129 komórki z bulku + podsieci bazy (najnowsze)

Branch `task/129-cells-basis` (od `task/128-series-panel`). Debug + testy zielone; Release i GUI NIESPRAWDZONE
(GUI 128 sprawdzone przez Claude 2026-12-09: Serie na serii k Ge OK; poprawki układu w 020e145).

- Panel `Komórka` → „Komórka z bulku”: Prymitywna / Konwencjonalna (puntukas `Symmetry.primitive_atoms` /
  `standardized_atoms`, spglib, symprec do ustawienia) - wynik w nowym oknie z grupą przestrzenną w nazwie, źródło
  bez zmian. `SupercellBridge::StandardizeCell` + `StandardizeCellJob` + `scripts/python/examples/cell_standardize.py`.
- `New Structure` → tabela bazy ma kolumnę `Sublattice` per wiersz („= lattice” albo P/I/F/C): każdy atom bazy
  powtarzany własną podsiecią (`ExpandBasisPerRow`). Diament = 2× C z F; mieszane podsieci wyłączają nakładkę
  komórki prymitywnej (centrowanie sieci jej już nie opisuje).

## 2026-12-09 - 128 panel Serie

Branch `task/128-series-panel` (od `task/127-calculation-series`). Debug + testy zielone (1956, 1951 przechodzi,
5 pominiętych), pytest serii zielony; Release i GUI NIESPRAWDZONE.

- `scripts/library/series_collect.py`: stan punktu (brak / w toku / ok / niezbieżny / błąd) i wyniki (puntukas
  VaspOutput), wielkość wykresu wg rodzaju: KPOINTS ΔE/atom względem najgęstszej, EOS E(V) + dopasowania (ase BM/Vinet
  z V0 i x0; puntukas B0/B0' z E i P przy V0 z x=1), AEXX przerwa, podmiany/SnB E - E_min tego samego składu,
  superkomórki E_defekt - E_bulk. Zapis `series_results.json` + `.tsv` do `<projekt>/analysis/series/<seria>/`
  (bez projektu: `<seria>_wyniki` obok), nigdy do folderu serii.
- Panel `Serie` (Analiza): folder serii, Zbierz / Wczytaj, liczniki stanów, wykres (tolerancja KPOINTS ±meV/atom
  i „zbieżne od N”, AEXX linia przerwy docelowej i AEXX z interpolacji), parametry dopasowań, tabela punktów.
- Następne (129): komórki z bulku w panelu Komórka (prymitywna / konwencjonalna) + edytor bazy {pierwiastek,
  przesunięcie, podsieć P/I/F/C} - patrz plan.

## 2026-12-09 - 127 serie obliczeń

Branch `task/127-calculation-series` (od `task/126-calc-types`). Debug + testy zielone (1953, 1948 przechodzi,
5 pominiętych), pytest serii/jobów zielony; Release i GUI NIESPRAWDZONE. Plan: `plans/2026-12-09-calculation-series.md`.

- Biblioteka skryptów, kategoria „Serie”: `series_kpoints.py` (siatki z listy albo z KSPACING), `series_eos.py`
  (x = L/L0, zawsze z x = 1, ISIF 2), `series_aexx.py` (HSE, AEXX, PRECFOCK do wyboru), `series_substitution.py`
  (pozycje i pierwiastki osobno, stany spinowe NUPDOWN, opcjonalnie ShakeNBreak; ładunek zachowany, MAGMOM usuwany).
  Wspólne `_series.py`: płaski folder na punkt z `run_computations`, w serii `submit_all.sh` (sbatch/qsub każdego
  punktu) i `run_series` (kolejno, pomija zakończone), `series.json`. `snb_generate.py` też tak.
- `run.job` → `run_computations` we wszystkich generatorach (job_*, ccd_inputs, NEB/dyfuzja).
- Znaczniki `# DefectStudio:` zawsze na początku INCAR (puntukas gubi komentarze - generatory dopisują je od nowa).
- Nowy typ `aexx_convergence`; `lattice_eos` = punkt pojedynczy (IBRION -1, NSW 0).
- `series_supercell.py` (zlecone w trakcie): superkomórki NxMxK bulku, opcjonalnie wakancja/podmiana w replice
  najbliżej środka, punkty `<rozmiar>/bulk` + `<rozmiar>/defect`, siatka k / powtórzenia.

## 2026-12-09 - 126 typy obliczeń w INCAR

Branch `task/126-calc-types` (od `task/125-code-editor` 24c519f). Debug + testy zielone (1953, 1948 przechodzi,
5 pominiętych); Release i GUI NIESPRAWDZONE.

- Typ i dodatki zapisane w INCAR jako komentarze VASP-owi obojętne: `# DefectStudio: typ = defect_relax_pbe`,
  `# DefectStudio: dodatki = hse06, triplet` (`IncarDocument::GetMarker/SetMarker`).
- `install/app/data/vasp/calc_types.yaml` (+ nadpisanie w `install/users/default/vasp/calc_types.yaml`): typy z
  listy użytkownika (EOS BB/RV, ISIF 3, zbieżność KPOINTS, defekt PBE, HSE Fast/Normal, ΔSCF FERWE/FERDO, relaksacja
  do fononów, fonony FD, CCD ES→GS, mapowanie CCD, SCF, DOS, LOCPOT, NEB) + dodatki (HSE06; spin: singlet, dublet,
  tryplet, multiplet - wzajemnie wykluczające się). Reguły `require`: `*`, lista, `>0`/`<=1E-7`, równość.
- Panel `Wejście VASP`: combo „Typ obliczeń”, pola dodatków, „pasuje: X / Ustaw” gdy brak typu, niespełnione
  wymagania = błędy na liście problemów, `Uzupełnij` wpisuje wartości z szablonów, menu `Szablon…` (zamiast 7
  presetów w kodzie). Test pilnuje, że szablon każdego typu spełnia jego wymagania.
- Decyzje użytkownika: HSE = ALGO Normal, warianty PRECFOCK Fast / Normal; relaksacja do fononów ISYM 2; EOS ISIF 2,
  stała sieciowa ISIF 3. Serie (EOS, KPOINTS, mapowanie CCD) = osobne zadanie.

## 2026-12-09 - 125 edytor kodu

Branch `task/125-code-editor` (od `task/122-vasp-input-editors` e29dd61). Dyskusja z Codexem o wspólnym widżecie
(`SST/tools/agents/runs/codeedit1/codeedit1-report.md`): wspólne repo `SST-CodeEditor` + historia undo hosta
(modelrt) - decyzja użytkownika: 125 teraz bezpośrednio na forku ImGuiColorTextEdit, wspólne repo później.
Build Debug + testy zielone (1949, 1944 przechodzi, 5 pominiętych); Release i GUI NIESPRAWDZONE.

- `TextEditorPanel`: zakładki (jeden plik = jedna zakładka, własne undo), pasek: Zapisz / Zapisz jako… / Znajdź /
  zamień / Komentarz / Białe znaki / Minimapa / Uruchom (F5); zamknięcie niezapisanej zakładki pyta.
- Zapis zachowuje BOM i CRLF pliku (`TextFileIO::DetectFormat/ApplyFormat`; fork trzyma tylko LF).
- PRIME także dla `Zapisz jako…`: nic nowego w folderze z wynikami VASP.
- `.py` po zapisie: `python_syntax_check.py` (samo `compile()`, bez `__pycache__`) w JobSystem → czerwony znacznik
  linii + status pod paskiem; po uruchomieniu z panelu Skrypty linie tracebacku (`ScriptRunFinished`) w zakładce
  skryptu. Parser: `Domain/Scripts/PythonTraceback`.
- Skrypty: `Dostosuj` (kopia skryptu z repo do biblioteki użytkownika, zastępuje go) i `Folder biblioteki`.

Do kliknięcia: dwa pliki w zakładkach, Ctrl+S, Zapisz jako do folderu z OUTCAR (odmowa), skrypt z błędem składni
(znacznik + tooltip), skrypt z NameError uruchomiony F5 (znacznik po zakończeniu), `Dostosuj`, minimapa.
Nie zrobione: zapamiętywanie otwartych zakładek między sesjami, wykrywanie zmiany pliku na dysku.

## 2026-12-09 - seria 122-124: edytory INCAR/KPOINTS (najnowsze)

Branch `task/122-vasp-input-editors` (od `task/115-...` b479384). Plan:
`docs/work/project/plans/2026-12-09-vasp-input-and-code-editors.md`. Build Debug + testy zielone (1943, 1938
przechodzi, 5 pominiętych); Release i GUI NIESPRAWDZONE; nic nie zmergowane.

| Commit | Co |
|---|---|
| 0b2a6da | 122 PRIME: edytor tekstu nie zapisuje pliku w folderze z wynikami VASP, proponuje `Zapisz jako nowe obliczenie` (`<folder>-N`, wejścia + edytowany plik, CONTCAR jako POSCAR); `IncarDocument` (komentarze/kolejność zachowane); `PoscarReader` wydzielony |
| d2fbed2 | 123 baza tagów `install/app/data/vasp/incar_tags.yaml` (~100 tagów, opisy PL; własne w `install/users/default/vasp/incar_tags.yaml`) + walidacja (typy, duplikaty, MAGMOM vs POSCAR, LDAU, NSW/IBRION, ICHARG/ISTART, ALGO hybryd, ISMEAR -5 w relaksacji) |
| 0b13ca2 | 123/124 panel `Wejście VASP` (dwuklik INCAR/KPOINTS w drzewie): INCAR - tagi wg kategorii z typowanymi polami, presety (relaks, SCF, DOS, HSE06, LOCPOT/FNV, NEB, fonony FD), problemy, zmiany vs dysk, widok tekstowy; KPOINTS - Gamma/MP/Auto/tekst, siatka z odstępu (reguła KSPACING) z tabelą |

Do kliknięcia: dwuklik INCAR w obliczeniu z OUTCAR (Zapisz wyłączony, nowe obliczenie tworzy `-2`), presety,
dodawanie tagu z wyszukiwarki, KPOINTS `Użyj` z tabeli, przycisk `INCAR jako tekst` → edytor tekstu z blokadą PRIME.
125 (lepszy edytor kodu) czeka na wspólne API widżetu z SemiconductorStudio (`SST/tools/agents/tasks/codeedit1.md`).

## 2026-12-08 - seria 114-121 (najnowsze)

Branch `task/115-volumetric-cache-and-profiling` (od `task/109-phonon-workspace`, 114 = 10fbf3a). Plan:
`docs/work/project/plans/2026-12-08-scripts-cache-snb-neb.md`, zadania `tasks/115..120`, raporty `reports/task-11x-*.md`.
Wszystko pisane ręcznie (bez Codexa). Build Debug + testy zielone; Release i GUI NIESPRAWDZONE; nic nie zmergowane.

| Commit | Co |
|---|---|
| 8bfb856 | 115 cache na dysku siatek WAVECAR/CHGCAR (`%LOCALAPPDATA%/DefectStudio/cache/volumetric`), batch orbitali w jednym procesie; poprawka `os.pread` puntukas na Windows (`pread_compat.py`) |
| dd009cc | 116 strefy Tracy (pętla klatki, panele, renderer, mosty Pythona); pomiar w Release czeka na uruchomienie aplikacji |
| be2d71e | 117 panel `Skrypty` (manifest YAML, formularz, uruchomienie na folderze, wyniki w `<projekt>/scripts_output`), F5 w edytorze, PPM `Uruchom skrypt…`; 118 profile serwerów + typ `server`, skrypty zadań relax/SCF/kontynuacja/fonony FD/NEB (nic nie wysyłają) |
| 216973c | 120 panel `Dyfuzja (NEB)`: profil + bariery + TSV + odtwarzanie obrazów; generowanie obrazów liniowo / wzdłuż krzywych sceny z niejednorodnym próbkowaniem, IDPP, zapis 00..NN |
| 8cf5dbd | 119 panel `ShakeNBreak` (ΔE vs zniekształcenie, najniższa → nowy folder) + `snb_generate.py` (shakenbreak niezainstalowany - nietestowane na prawdziwym pakiecie) |
| ca1bd86 | 121 builder w `Skrypty` → zakładka `Builder`: łańcuch skryptów biblioteki → wygenerowany skrypt Pythona |
| 90b233b | fonony FD domyślnie przez STARY dephonopy (stary puntukas z `DS_OLD_PUNTUKAS` / `Vendor/puntukas_tools` - jeszcze go nie ma), checkbox `Nowa wersja` = phonopy na puntukas_tools2; shakenbreak 3.4.4 zainstalowany i `snb_generate.py` przetestowany; panel SnB czyta foldery `Dimer` |
| 61f9fc6 | awaria przy starcie bez monitora (ImGuiNotify `Monitors[-1]`); geometria zminimalizowanego okna nie jest zapisywana |

Pełny Debug po 61f9fc6: 1926 testów, 1921 przechodzi, 5 pominiętych. Klikanie w GUI nieudane: sesja Windows bez
ekranu (zrzuty/wejście nie działają) - powtórzyć przy aktywnym pulpicie.

Do zgłoszenia/sprawdzenia: dephonopy `generate_finite_displacements` nie działa z nowym puntukas
(`reset_structural_relaxation`); puntukas `Wavecar` używa `os.pread` (brak na Windows). Profile serwerów kopiuje
użytkownik do `install/users/default/scripts/servers/` (gitignored).

Ostatnia aktualizacja: 2026-10-20 (seria 108b-e zrobiona; Debug + Release zielone: 1826 testów, 1821 przechodzi, 5 pominiętych). Branch: `task/109-phonon-workspace` (od `task/105-ccd-analysis`, ten od
`dev` 3739e5b). Nic nie jest zmergowane do `dev`/`main`; merge dopiero po sprawdzeniu GUI przez użytkownika i
pełnym buildzie Debug + Release (skill `full-build-verify`).

## Plany (źródło prawdy)

- `docs/work/project/plans/2026-10-13-phonon-workspace.md` - fonony dla wielu defektów (109a-111), tabela stanu.
- `docs/work/project/plans/2026-10-13-structure-building-gizmo.md` - budowanie komórek gizmo (112a-112g), status.
- `docs/work/project/plans/2026-10-14-vibration-animation.md` - uniwersalna „Animacja drgań” (108a-d) z decyzjami.
- `docs/work/project/plans/2026-10-11-figure-module.md` - moduł rycin (matplotlib), 111 to zalążek.
- `docs/work/project/plans/2026-10-20-python-session-and-scripts.md` - inwentarz Pythona + propozycja (sesja ze
  zmiennymi, skrypty z szablonu, debugger VS Code, `ds` read-only), po 2 rundach z codex; czeka na decyzje (§7).
- `docs/work/project/plans/2026-10-20-figures-tsv-origin.md` - ryciny matplotlib + wspólny styl ImPlot/matplotlib
  (`plot_styles.yaml`) + jeden eksport TSV pod Origin (F0-F4), po 2 rundach z codex; pytania w §5 (m.in. test w Originie).
- Zadania: `docs/work/project/tasks/<NN>-*.md`, raporty: `docs/work/project/reports/task-<NN>-*.md`.

## Zrobione (commity na branchu, build Debug + testy zielone, GUI NIESPRAWDZONE)

| Commit | Co |
|---|---|
| 95c3e16 | jeden podświetlony wiersz w tabeli zestawów |
| 43cd734 | 109a: trzy okna `Fonony` / `Fonony: mody` / `Fonony: wykresy` na wspólnej sesji; EditorLayer.cpp podzielony |
| fe8d7d4 | 112a ułamki sieci w G/R/S (`G X 1/8`, Ctrl 1/8, Ctrl+Shift 1/24, `U`), 112b `Shift+D` kopia w miejscu |
| e652b74 | 109b przypadki (phonon_panel.yaml v2, migracja v1) |
| 35e7942, 7f4ab9f | 112c panel Komórka (edycja, powtórz komórkę, zawiń), 112d Dodaj podsieć + nowa komórka |
| 90daab5, f380b18 | 110 DataTableIO + adaptery wykresów i eksport TSV/CSV/schowek |
| a98a8aa, c8c61c3 | 112e przyciąganie do celów + `V` oś z dwóch atomów, 112f `P` punkt obrotu, `D` odległość od atomu |
| 489a5a8 | 109c kolejka wsadowa; zmiana przypadku nie anuluje liczenia |
| 802cd18 | 109d porównanie (oś E_ZPL−E, normalizacja, tabela Porównanie) + 111 ryciny matplotlib |
| 099b894, 0636acb | 108a pole drgań + mieszanie modów zdegenerowanych, 112g Powtórz/Odbij/`Shift+R` |
| 970f8cd | 108b animacja kierunku ΔQ (przejście GS ↔ ES, drganie wokół GS), stan animacji per przypadek |
| d0c7246 | 108c mod bulku w q (`phonon_mode.py`, modulacja phonopy na N×M×K komórki prymitywnej), bulk i dyspersja per przypadek |
| fe0329e | 108d klik/przeciąganie po dyspersji, liczenie po puszczeniu, stałe katalogi `bulk_mode_q…` |
| 3cba960 | 108e porównanie ΔR: ΔQ (CCD), max ΔR, atomy 90 % ΔQ², pokrycie modami, wykres ΔQ²(r), podobieństwo ΔR |

Testy Debug i Release: 1826, 1821 przechodzi, 5 pominiętych (oczekiwane: 2 przez `DS_PYTHON_CAPI_AVAILABLE=0`, 3 wymagające
danych z klastra/dysku O:).

## W toku / następne

**2026-11-17 - plan 113a-g w toku:** `plans/2026-11-17-phonon-server-results-and-comparison.md`:
odczyt wyników z serwera (P: = sjcm_mgr, embedding 9..50, HR, lineshape), defekty dodawane z folderu jak w
termodynamice, PL eksperymentalne z pliku, metody HR + cutoff, zbieżność po n, generator zadań na serwer.
- f1d41a4 113a import wyników HR z serwera (P: 12×12×1: S 1,4221, ZPL 3,452 eV), b300e0e 113f1 czytnik tabel +
  widmo eksperymentalne (Domain). Debug: 1844 testy, 1839 OK, 5 pominiętych. GUI niesprawdzone.
- 51e914d 113e (defekty z folderu jak w termodynamice, ukrywanie, „Porównaj wszystkie widoczne”, nowe foldery
  skanowane przy otwarciu projektu) + 113b (metoda HR, cutoff, σ_max). Debug: 1864 testy, 1859 OK, 5 pominiętych;
  pytest 100 OK, 1 stary błąd (`test_check_include_directions`). Dimer 9×9×1: displacements 1,4067 (bez cutoff) /
  1,4222 (emb., auto); approximate_forces 0,788 / 0,824 (12×12×1) / 0,876 (24×24×1) - rośnie z n, FC bulku przy
  defekcie C-C jest przybliżeniem.
- ac33ab0 113f2 (PL eksperymentalne na wykresach i w porównaniu) + 113d (generator zadania; szablony = zasoby
  użytkownika w `install/users/default/scripts/server_templates/`, gitignored, nigdy w repo; kopie zmieniane też
  poza CONFIG - lista w `job.json`).
- 113c (zakładka „Zbieżność”, eksport serii pod Origin jak `lineshape.py`) + 113g (wektor jednego modu z
  `modes.h5` na żądanie; A1 199,82 meV w 12×12×1). Debug: 1904 testy, 1899 OK, 5 pominiętych; pytest 124 OK +
  1 stary błąd. Cały plan 113a-g zrobiony; **GUI niesprawdzone** - lista kliknięć w raportach `task-113*.md`.
- Odkryte: test `JobSystemHierarchyTests` raz padł w pełnym przebiegu (30/30 osobno OK) - niestabilny pod obciążeniem.

Zakres zatwierdzony 2026-10-20 (pamięć `vibration-108-scope`) jest zrobiony: 108b-e + persystencja per przypadek
+ porównanie wielu defektów. Raporty: `reports/task-108b…108e-*.md` (odstępstwa od zadań opisane na końcu).

1. Użytkownik klika GUI (lista niżej) - nic z 108a-e nie było oglądane w aplikacji.
2. Otwarte pomysły (nie zlecone): grupowanie zestawów `bulk_mode_q…` w tabeli zestawów (przy dużej liczbie kliknięć
   na dyspersji), unieważnianie cache porównania po mtime (dziś tylko „Odśwież”), mieszanie 3-krotnych multipletów.
3. Struktury dalej (opcjonalnie): malowanie wzoru pierwiastków, czyszczenie pozycji, powiązane pozycje (spglib).
4. Merge do `dev` dopiero po GUI + pełnym Debug/Release.
5. Python (osobny tor, nic nie zaczęte): plan `2026-10-20-python-session-and-scripts.md`, pytania w §7.
   Znaleziony ukryty błąd: `InteractiveProcess::Terminate()` robi `join` przed zamknięciem joba (etap P0).
6. Ryciny/TSV (osobny tor, nic nie zaczęte): plan `2026-10-20-figures-tsv-origin.md`, pytania w §5.

**2026-12-07:** pierwsza próba GUI - aplikacja padła (asercja ImGui przy „+” na pasku zakładek renderera,
poprawka b0a6189, zbudowany tylko Release) i okno Fonony okazało się niezrozumiałe. Wybrany nowy układ: lista
defektów z lewej + zakładki Dane / Widmo / Wyniki / Eksperyment; „przypadek” → „defekt”, „zestaw” → „wynik”.
Plan: `tasks/114-phonon-window-layout.md` (sekcja „Implementation plan”), szkic listy w `tasks/114-draft/`.
Robić **bez codex**, ręcznie, dopiero na sygnał użytkownika.

**2026-12-08:** task 114 zrobiony ręcznie (raport `reports/task-114-phonon-window-layout.md`): lista defektów +
zakładki, „defekt”/„wynik” we wszystkich panelach fononów i komunikatach sesji (także nagłówek eksportu porównania
`Defekt`/`Wynik`, domyślna nazwa `Defekt 1`). Debug: build + testy (wynik w commicie). **GUI niesprawdzone** -
ścieżka kliknięć na końcu raportu.
Następne wg użytkownika: plan `plans/2026-12-08-scripts-cache-snb-neb.md` - cache wycinków WAVECAR/CHGCAR/CHG
(puntukas czyta wybrane pasma, brak zapisu), profilowanie (Tracy jest, zero stref w panelach), biblioteka i
kompozytor/builder skryptów + mały edytor + biblioteka `job`/`run_computations` per serwer, ShakeNBreak, NEB/dyfuzja.
Znalezione: tooltip w `PhononModesPanelConvergence.cpp` ma „Udział ??? przekracza…” (znak utracony wcześniej).

## Do kliknięcia (GUI)

Fonony: podświetlenie wiersza, 3 okna, przełączanie przypadków, `Policz zaznaczone`, `Porównanie`, `Eksport…`,
`Rycina…`, wykresy wyglądają jak wcześniej (rysowanie przeszło na adaptery), „Animacja drgań” + `Mieszanie θ`,
źródło `kierunek ΔQ` (wymaga ponownego `Policz CCD`, potem `Otwórz geometrię GS`, Ruch, Zasięg, suwak Q),
źródło `mod bulku w q` (FC bulku w przypadku, np. `sjcm_mgr/hBN/bulk/phonons/vasp_661`: `Policz dyspersję` - nowa,
bo stara nie ma `qpoints.tsv` - potem klik na krzywej w `Fonony: wykresy` → Dyspersja, przeciąganie linii,
`Otwórz superkomórkę bulku`, ostrzeżenie o fragmencie i `Użyj N×M×K`), Porównanie: nowe kolumny ΔR, wykres
ΔQ²(r), tabela „Podobieństwo ΔR”; zmiana przypadku przywraca jego źródło/q/gałąź/θ i nic nie startuje samo.
Struktury: `G X 1/8`, `Shift+D`, panel Komórka (podsieć, powtórz 1×1×2), tryb Cele (Ctrl), `V`, `P`, `D`,
`Przekształć` → Powtórz/Odbij, `Shift+R`. Uwaga: dawne `Shift+D` „ustaw widok jako domyślny” jest tylko w palecie.

## Decyzje użytkownika (skrót; szczegóły w planach)

- Przypadek = jedno przejście GS→ES jednego defektu w jednym ustawieniu; warianty = zestawy w przypadku.
- Podświetlenie: tylko jeden wiersz (ostatnio otwarty zestaw), pozostałe wczytane jako znacznik.
- Struktury: NIE generator z grupy przestrzennej/Wyckoffa („vesta już tak robi i nie jest to wygodne”), tylko
  gizmo w stylu Blendera, przyciąganie, transformacje względem atomów.
- 108: niewspółmierne q = fragment + podpowiedź superkomórki; ΔQ = oba tryby z przełącznikiem; suwak mieszania
  modów zdegenerowanych od razu.

## Zasady pracy (nie wszystkie są w AGENTS.md/CLAUDE.md)

- Folder pracy magisterskiej i dysk O: tylko do odczytu; nigdy nie kopiować LOCPOT/CHGCAR/WAVECAR z klastrów;
  nie zlecać zadań na klastrach; po pracy przez OpenVPN zamknąć połączenie.
- Prywatne repo w `Vendor/` (groupy, puntukas_tools2, dephonopy) - gitignored, nigdy nie commitować.
- Push/merge tylko na prośbę użytkownika (prośba 2026-10-14: utrzymywać ten branch wypchnięty na GitHub).
- Nie zamykać DefectStudio.exe użytkownika; nie uruchamiać drugiej instancji, gdy użytkownik pracuje.
- UI: ścieżki względne do projektu (pełna w tooltipie), etykiety z lewej/nad polem, tooltipy wszędzie,
  wyłączone przyciski mówią dlaczego, DragFloat dla wartości ciągłych, jeden akcent podświetlenia.
- Codex: `cat prompt.md | codex exec -C . -s workspace-write -c 'windows.sandbox="unelevated"'
  -c 'model_reasoning_effort="high"' -o result.md -`; w promptach zawsze STYLE RULE (bez przeformatowania)
  i „Do NOT run MSBuild” (zawieszone węzły MSBuild blokują .tlog; budować z `-nodeReuse:false`).
- Build na tej maszynie: `DS_TOOLSET=msc-v143`, `scripts\Windows\GenerateProjects.bat` po dodaniu plików,
  MSBuild z instalacji VS (na laptopie ścieżka może być inna - patrz CLAUDE.md).
