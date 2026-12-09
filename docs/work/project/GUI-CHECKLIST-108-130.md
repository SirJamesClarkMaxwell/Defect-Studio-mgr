# Lista kliknięć: seria 108–130 przed mergem do `dev`

Build: `task/130-manifest-paths`. Debug zielony. Release zielony dla 4f08dbc (do 129: 1953 testów przeszło, 0 padło).
Zaznacz `[x]` albo dopisz uwagę pod punktem. Szczegóły kroków są w `reports/task-<NN>-*.md`.
Punkty oznaczone (C) przeklikał już Claude: wystarczy rzut oka.

## Projekt i pliki
- [ ] 130 Stary projekt sprzed przeniesienia repo na D: otwiera się z folderami danych (dawniej „ignoring project root”).
      Po zapisie projektu `manifest.yaml` ma ścieżki względne.
- [ ] 125 Edytor: dwa pliki w zakładkach, `*` przy zmianie, Ctrl+S, zamknięcie niezapisanej zakładki pyta.
- [ ] 125 `Zapisz jako…` do folderu z OUTCAR kończy się odmową. Plik z CRLF po zapisie nadal ma CRLF.
- [ ] 125 Skrypt `.py` z błędem składni: po zapisie czerwony znacznik linii z tooltipem i status pod paskiem.
- [ ] 125 Skrypt z NameError, F5 → Skrypty → Uruchom: po zakończeniu znacznik w zakładce skryptu.
- [ ] 125 Skrypty: `Dostosuj` (kopia w bibliotece użytkownika) i `Folder biblioteki`. Minimapa i białe znaki.

## VASP: wejście, typy, serie
- [ ] 122–124 (C) Dwuklik INCAR w obliczeniu z OUTCAR: Zapisz wyłączony, nowe obliczenie tworzy `-2`.
- [ ] 123–124 (C) Tag z wyszukiwarki, KPOINTS `Użyj` z tabeli, `INCAR jako tekst` → edytor z blokadą PRIME.
- [ ] 126 Combo „Typ obliczeń”, dodatki (HSE06, spin), `Uzupełnij`, menu `Szablon…`, niespełnione wymagania na liście.
- [ ] 127 Skrypty → kategoria „Serie”: KPOINTS / EOS / AEXX / podmiana / superkomórka → foldery punktów,
      `submit_all.sh`, `run_series`.
- [ ] 128 (C) Panel `Serie`: Zbierz / Wczytaj, wykres, tolerancja KPOINTS, tabela punktów.
- [ ] 129 `Komórka` → „Komórka z bulku”: Prymitywna / Konwencjonalna w nowym oknie. `New Structure`: kolumna
      `Sublattice` (diament = 2× C na F).

## Skrypty, zadania, SnB, NEB (117–121)
- [ ] 117 RMB folder → `Uruchom skrypt…` → `Zbierz energie` → `Otwórz folder wyników`.
- [ ] 118 Profil serwera w `install/users/default/scripts/servers/` → `Zadanie - SCF` / `Zadanie - fonony`.
- [ ] 119 `ShakeNBreak` → `Skanuj` → `Pokaż w 3D` → `Kopiuj najniższą…`.
- [ ] 120 `Dyfuzja (NEB)` → `Generuj` wzdłuż krzywej → `Podgląd` → `Zapisz obrazy` → `Wyniki` z suwakiem obrazów.
- [ ] 121 Skrypty → `Builder`: łańcuch dwóch skryptów → wygenerowany skrypt.
- [ ] 115/116 Orbital z WAVECAR drugi raz otwiera się szybciej (cache). Opcjonalnie Tracy w Release.

## Fonony (108–114)
- [ ] 114 Okno Fonony: lista defektów + zakładki Dane / Widmo / Wyniki / Eksperyment. `+ Z folderu…`, Up/Down.
- [ ] 113 Wyniki z serwera (`Wczytaj wyniki z serwera…`), zakładka Zbieżność, PL eksperymentalne, `Zadanie na serwer`.
- [ ] 108 „Animacja drgań”: `Mieszanie θ`, źródło `kierunek ΔQ`, źródło `mod bulku w q` (klik na dyspersji).
- [ ] 109–110 Porównanie, `Eksport…`, `Rycina…`. Wykresy wyglądają jak wcześniej.

## Struktury (112)
- [ ] `G X 1/8`, `Shift+D`, panel Komórka (podsieć, powtórz 1×1×2), tryb Cele (Ctrl), `V`, `P`, `D`,
      `Przekształć` → Powtórz / Odbij, `Shift+R`.
