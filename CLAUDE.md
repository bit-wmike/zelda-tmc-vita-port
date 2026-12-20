# CLAUDE.md – Übergabe für Claude Code (Stand v0.1.16, 20.12.2026)

Diese Datei liest Claude Code beim Start automatisch. Sie fasst alles zusammen, was
für die Weiterarbeit am **PS-Vita-Port von Zelda: The Minish Cap** nötig ist.

## Zusammenarbeit mit Mike
- Sprache: **Deutsch**. Kurz, ehrlich, ohne Schönfärberei; Widerspruch und eigene
  Einschätzung sind erwünscht. Sparsam mit Tokens; bei Hintergrundarbeit erst melden,
  wenn sie fertig ist.
- Claude schreibt den Code (80–100 %). Mike testet auf seiner **PS Vita Slim PCH-2016
  (HENkaku)** und schickt `ux0:data/tmc/minishcap-log.txt` (+ `minishcap-log_prev.txt`), Screenshots,
  Spielstand (`tmc_eu.sav`) und Quick-States (`ux0:data/tmc/dumps/`).
- Mike nutzt Linux (Raspberry Pi 5), kein Windows.
- Wenn Mike „Breitbild“ sagt, meint er fast immer die **Weitsicht** (Full View, bis 400×240).
- Ziele: Weitsicht möglichst immer, konstanter Zoom (kein Hin und Her), konstante 60 FPS,
  sonst lieber stabile 30 FPS als Ruckeln/Verlangsamung. Viele Komfortfunktionen,
  Cheat-Menü, Touch/Rückseite, Karten-/Status-Overlay.
- Versionsnummer muss in der App sichtbar sein (LiveArea/Startbildschirm).

## Log-Regel (gilt für alle Vita-Spiele und -Ports, von Mike festgelegt am 06.12.2026)
- Immer ein **ausführliches Log** im Vita-Datenordner des Spiels: beim Start Version, Datum/Uhrzeit,
  Taktfrequenzen, Akku (%, Spannung, Temperatur), Speicher; Einstellungen; regelmäßige Statuszeilen
  (Spielfortschritt bzw. Szene/Ort); Meilensteine und Szenenwechsel mit Zeit; Leistung alle ~30 s (FPS,
  CPU-Zeit pro Bild, Speicher, Akku); Ruckler (> 100 ms); Fehler, Watchdog/Absturz-Hinweise.
  Häufige Ereignisse drosseln (Zähler statt Log-Flut), jede Zeile sofort flushen.
- Dateiname **nie nur `log.txt`**, sondern immer `<spielname>-log.txt`, voriger Lauf `<spielname>-log_prev.txt`
  (vor dem Umbenennen das alte `_prev` löschen – die Vita überschreibt beim rename nicht).
- Außerdem gewünscht: optionaler **30/60-FPS-Schalter** im Menü und eine kleine, unaufdringliche
  **Eckanzeige FPS/CPU/Akku** (ca. 13 px, halbtransparent, abschaltbar; kleiner als in Desert Vacuum).

## Git-Regeln (wichtig)
- Repo: `https://github.com/bit-wmike/zelda-tmc-vita-port`, Branch **`main`**.
- **Nur in Mikes eigene Repos pushen** (origin). Nie zu `upstream` (EstebanPdN/zelda-tmc-3ds)
  oder anderen fremden Repos.
- Commit-Autor: `bit-wmike <295828+bit-wmike@users.noreply.github.com>` – keine private
  Mailadresse, keine Passwörter/Accounts/Adressen ins Repo.
- Commit-Nachricht: `Vita x.y.z: <kurze Zusammenfassung>` + Stichpunkte (Englisch).
- Keine ROM-Daten und kein Nintendo-Artwork committen (`sce_sys_local/` ist git-ignoriert).

## Projektaufbau
- Basis: zeldaret/tmc (Decomp) → Project Picori (native Engine, Breitbild, Reborn-Komfort)
  → EstebanPdN/zelda-tmc-3ds (32-Bit-ARM, EU-Erkennung, Karten-/Status-Bildschirm).
  Basis-Commit `5ebc387`, Vita-Port in `platform/vita/`. Lizenz GPL-3.0.
- Shared Code wird mit `TMC_3DS` **und** `TMC_VITA` gebaut (3DS-Hardware durch
  `compat/3ds.h` + `common/platform_core.c` ersetzt). USA-Basis mit Laufzeit-Erkennung der EU-ROM.
- `platform/vita/common/` (Host + Vita): Config `tmcvita.ini`, PPU-Frontend
  (`port_ppu_vita.c`, Software-PPU auf 3 Kernen), Audio, UI/Menü/Cheats/Overlay
  (`vita_ui.c`), Quick-State, Diagnose-Log (`tmc_diag.c`), Tempo (`platform_core.c`).
- `platform/vita/source/` (nur Vita): vita2d-Video (`vita_video.c`, Skalierung/KeepZoom),
  Eingabe, Audio, main.
- `platform/vita/host/`: headless Testbuilds und Test-Hooks (`host_boot.c`, `host_platform.c`).
- Weitsicht-Logik: `port/port_linked_stubs.c` (Kamera, Fallback, HUD-Breite),
  `port/port_3ds_full_view_policy.*` (Entscheidung + Fallback-Gründe), Renderer
  `port/ppu/src/mode1.c` (Schatten-Tilemaps, NEON, `-O3`).
- Kachelsatz-Kontexte (Minish-Dorf): `port/port_ws_tileset.*` + `virtuappu_mode1_ws_alt_*` in `mode1.c`.
- Overlay/Karte: `port/port_second_screen.c`, `port/port_second_screen_worldmap.c`.
- Doku: `README.md` (Englisch), `platform/vita/README.md` (deutsche Anleitung, Steuerung,
  Test-Schalter), `COPYRIGHT.md`, `THIRD-PARTY-LICENSES.md`.

## Bauen
```sh
# VitaSDK (falls nicht vorhanden, ~1,5 h): sudo bash platform/vita/tools/bootstrap_vitasdk.sh
export VITASDK=/usr/local/vitasdk PATH=$VITASDK/bin:$PATH
cd platform/vita
make TARGET=vita vpk -j8   # -> build-vita/TheMinishCap_Vita_<VERSION>.vpk + tmc_vita.elf
make TARGET=host -j8       # x86 32-Bit headless (braucht gcc-multilib)
make TARGET=armhost        # ARMv7, gelinkt auf 0x81000000 wie die Vita, läuft unter qemu-arm
```
- Version steht in `platform/vita/VERSION`. Zu jeder VPK die passende ELF als
  `tmc_vita-<version>.elf` mitliefern (für Absturz-Analysen).
- **Host-GCC ist nachsichtiger als Vita-GCC 15** → vor jeder Version `make TARGET=vita` bauen.
- Seit 0.1.9 eigenes Linker-Skript `platform/vita/vita.ld` (Standard + ≥ 16 KiB Lücke vor
  dem Datensegment), sonst bricht vita-elf-create ab, wenn der Text knapp unter einer
  64-KiB-Grenze endet.
- Für Host-Tests braucht man Mikes eigene EU-ROM (SHA-1 `cff199b36ff173fb6faf152653d1bccf87c26fb7`);
  sie liegt **nicht** im Repo. Mike muss sie bereitstellen.

## Testen (Host)
`build-host/tmc_host rom.gba <frames> <ausgabeordner> [skript]` – Skriptzeilen
`<frame> <tastenmaske-hex>` (Bits: `TMC_KEY_*` in `common/tmc_platform.h`; z. B. A=1, B=2,
Select=4, Start=8, rechts=10, links=20, oben=40, unten=80, R=100, L=200).
Das Arbeitsverzeichnis enthält `tmcvita.ini` (Weitsicht: `widescreen=1` + `full_view=1`),
optional `tmc_eu.sav` und `dumps/` (für Quick-Load). Das Titel-Intro dauert ~400 Frames,
der Boot-Warp passiert erst danach.

Wichtige Schalter (Umgebungsvariablen):
- `TMC_DUMP=500,600` Einzelbilder (PPM, Frame-Größe = gerendertes Bild, z. B. 400×240/266×160)
- `TMC_BOOT=area,room,x,y[,layer]` (hex, Layer Standard 1) direkt ins Spiel;
  `TMC_BOOT_STORY=0/1/2` (Standard 1: Prolog-Flags gesetzt, Link steuerbar; 2: zusätzlich
  Erd-Element/`LV1_CLEAR`, nötig für Hyrule-Stadt `2,0,…`); `TMC_PLAYER_LOG=n` alle n Frames
  Position/Aktion/Steuerung. Steuerung greift erst nach dem Gebietsnamen-Banner (~Frame 485). `TMC_WARP_AT="frame:area,room,x,y"`
  zweiter Warp (z. B. nach Quick-Load)
- `TMC_QSAVE_AT` / `TMC_QLOAD_AT=frame` (lädt den neuesten State aus `dumps/` im Arbeitsordner)
- `TMC_VIEW_LOG=1` pro Frame Bildgröße, KeepZoom, Substate, UI-State, Scroll, Kamera
- `TMC_PPU_DEBUG=1` Weitsicht-Fallback-Grund; `TMC_FV_DEBUG`, `TMC_LIST_ROOMS`
- `TMC_OVERLAY_DUMP=frame`, `TMC_OVERLAY_SEQ="t:x,y;d:dx,dy;p:n"`, `TMC_DETAIL_DUMP=1`
- `TMC_OAM_DUMP`, `TMC_BG0_DUMP`, `TMC_MSG`/`TMC_MSG_AT`, `TMC_TEXT_DUMP`, `TMC_GLOBAL_FLAG`
- `TMC_LANG=4` (Deutsch), `TMC_CHEAT_ALL=1`, `TMC_AUDIO_SYNC=1` (bit-genau), `TMC_FAST=1`
- `TMC_OLD3DS_PROFILE=1` + `TMC_PPU_TIMING=frame` + `TMC_NOTHREADS=1` Renderzeit messen
  (callgrind: `--toggle-collect=TmcHost_TimedRender`)

Nützliche Boot-Ziele: Steppe `3,1,1f8,158`; Minish-Wald `0,0,268,1a0`; Deepwood `48,0,80,e0`;
Innenraum `22,11,70,5c`. Portal-Test (erstes Schrumpfen): Mikes Quick-State laden, dann
`TMC_WARP_AT=480:0,0,148,370` und Skript `540 20 / 600 0 / 620 100 / 628 0`
(von rechts auf den Stumpf, R drücken).

Prüfregeln vor jeder Version:
1. Renderer-Änderungen müssen **Bild für Bild identisch** sein: Host neu gegen alte Version
   (gleiche Boot-Ziele/Skripte, PPMs byteweise vergleichen); Abweichungen nur dort, wo gewollt.
2. Parity-Fuzzer (x86 und ARM):
   ```sh
   gcc -m32 -O2 -DVIRTUAPPU_TESTING -DMODE1_GBA_WIDTH=400 -DMODE1_GBA_HEIGHT=240 -DTMC_VITA \
     -Iport/ppu/include -Iport/ppu/src port/ppu/tests/mode1_native_fast_path_test.c port/ppu/src/mode1.c -o fz && ./fz
   arm-linux-gnueabihf-gcc -O3 -static -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard <gleiche Flags> -o fz_arm && qemu-arm fz_arm
   ```
   (auch `mode1_draw_order_profile_test.c`). Erwartet: `PASS (4096 total scenes …)`.
3. `tools/difftest.sh` (armhost vs. armlow) bei Änderungen an Speicher/Zeigern.
4. Vita-Build (GCC 15) muss ohne Fehler durchlaufen.
- Leistung abschätzen: ARM-Instruktionen per qemu-Plugin zählen; Kalibrierung aus Mikes Logs
  ≈ 0,8 ms pro Mio. Instruktionen (Weitsicht, 3 Threads). Ziel < 16 ms pro Frame.

## Stand der Technik (was schon gelöst ist)
- 0.1.4: Entity-„gelöscht“-Prüfung per Vorzeichen war auf der Vita falsch (Speicher > 0x80000000);
  alle gthread-Funktionen erzwungen. (0.1.3 nie installieren.)
- 0.1.5: Zusatz-Item-Slots (Soft-Slots) laufen auf der Vita; EU-Text lokalisiert.
- 0.1.6: Weitsicht bleibt bei Dialogen/Bannern.
- 0.1.7: raumgroße Weitsicht überall (Raum gedeckelt auf 400×240, Räume ≤ 240×160 normal),
  konstanter Zoom (`TmcVita_KeepZoom`: kleineres Bild mit Rand statt Zoomsprung, Menüs
  behalten ihren Maßstab), „Bildrate 30 (konstant)“.
- 0.1.8: Renderer in der Weitsicht 2–3,5× schneller (Old-3DS-Profil, Kachelpfade, zweistufiger
  Compositor, NEON, `-O3`), Tempo-Schutz (`PaceAllowsPresent`: liegt das Spiel ≥ 2 Takte
  zurück, wird ein Bild nur berechnet, nicht gezeichnet; Log `catchup=`). Mikes Log:
  überall 59,9 FPS, ppu max ~15 ms.
- 0.1.9 (letzte Version, gepusht als `254fe7e`):
  - Nebel/Lichtstrahlen (BG3 per HDMA) über das ganze Weitsicht-Bild
    (`virtuappu_mode1_bg3_hdma_extend`, HDMA-Tabelle auf Bildhöhe gestreckt).
  - Doppelte Textbox („Gegenstand erhalten“) behoben – Band folgt `gTextRender.message`.
  - Minish-Portal: Drehung bleibt in der Weitsicht (PL_USE_PORTAL erlaubt camera_target = NULL);
    Nahaufnahme (`GAMEMAIN_MINISHPORTAL`) fällt im ersten Frame auf 240×160 zurück
    (`Port_WidescreenNativeScene`), BG-Puffer werden in `src/game.c` neu gefüllt;
    die Fall-Szene (Subtask 6) behält den Zoom. Bei Ansichtswechsel mit gehaltener
    Kamera bleibt die Bildmitte erhalten (`Port_WidescreenSnapGameplayCamera`).
  - Breitbild: Port rechnet mit den 266 Spalten, die die Vita zeigt (vorher 282 → R-Prompt
    abgeschnitten, Link versetzt), `PublishWideWindow` in `port_ppu_vita.c`.
  - Overlay-Detailkarte: 17 Gebietskarten zu einer Karte zusammengesetzt (Nähte gefüllt),
    Zoom 2×/3× (R/L, „ZOOM“), Verschieben per Touch/Steuerkreuz/Stick, Tipp auf Gebiet springt hin.
  - Vita-Linker-Skript (s. o.), neue Host-Hooks (TMC_WARP_AT, TMC_VIEW_LOG, TMC_DETAIL_DUMP, TMC_BG0_DUMP).

- 0.1.10: **Fremde Kacheln im Dorf der Minish behoben.** Ursache war nicht die
  Schatten-Tilemap: `minishVillageTileSetManager.c` tauscht je nach sichtbarer Region den
  ganzen BG-Kachelsatz (VRAM 0x0000–0x3FFF + 0x8000–0xBFFF) und die Paletten 4–14
  (5 Gruppen). 240×160 zeigt nie zwei Gruppen, 400×240 schon. Lösung: pro Schattenzelle
  ein Kontext (`virtuappu_mode1_ws_alt_ctx`, 0 = VRAM, 1..3 = Kachelsatz aus ROM +
  Palette, erweiterte Palettenbänke 16k..; Compositor-Codes: Layer jetzt ab Bit 12).
  Zelle→Gruppe: Region-Rechteck, sonst die Gruppe, die der GBA für 240×160-Ansichten mit
  dieser Zelle lädt (`BuildCellGroups`). Ohne Kontexte bitgleich (Regression + Fuzzer).
  Host-Repro: `TMC_BOOT=1,0,158,78` bzw. `1,0,270,1d0`, `1,0,1f0,a0` (vorher Müll/Balken).
  Hyrule-Stadt (3 Slots à 8 KiB, Orakel-Haus) läuft über dasselbe Modul, auf dem Host geprüft
  (`TMC_BOOT_STORY=2 TMC_BOOT=2,0,1f8,380` / `c0,240`, Lauf über die Regionsgrenze).
  Menü „Ansicht: GBA / Breitbild / Weitsicht“, frische Installation = Weitsicht.
  Bootstrap lädt libelf aus vitasdk/artifacts (deb.debian.org ist in Claude-Cloud gesperrt).
  Cloud-Hinweis: `g++-arm-linux-gnueabihf` deinstalliert `gcc-multilib`; dann
  `ln -s x86_64-linux-gnu/asm /usr/include/asm` für den Host-Build.

- 0.1.11: Overlay-Cache (`port/port_second_screen_memo.*`, LRU bis 16 MiB, exakter
  Schlüssel aus allen Eingaben): Hintergrund, Platten, Knöpfe, Ringe, Detail-/Weltkarte.
  Malen 14–34 M → 1,4–4,5 M Instr. (x86), 266 Overlay-Dumps byteweise gleich. Noch direkt:
  `DrawUnrevealedRegions` (3,2 M), Dungeon-Leinwand, alles Animierte. Neue Hooks:
  `TMC_OVERLAY_SEQ` Schritt `z:±1` (Zoom), `TMC_OVERLAY_EVERY=n`.

- 0.1.12: Log heißt `minishcap-log.txt` (+ `_prev`), alte `log.txt` werden gelöscht.
  Neu: Datum/Uhrzeit, Bus-/GPU-Takt, Akku-Details beim Start; `[status]` alle 5 s
  (Bildgröße, Fallback-Grund, Akku, Takt); `[view]` bei Bildgrößenwechsel (nach 10 stabilen
  Frames); `[hitch]` für Bildabstände > 50 ms; `t=` Laufzeit in allen Statuszeilen;
  `[fatal]`. Renderer unverändert. Eckanzeige „Leistungsanzeige“ (FPS, CPU ms/Bild, Akku).
- 0.1.13: **Kreisfenster in der Weitsicht** (`port/port_ws_window.*`): Iris-Blende
  (`sub_0801E1EC`) und Laternenlicht dunkler Räume (`sub_0801E160`, 24 Räume, z. B.
  Deepwood 48/10, 33/03) schreiben WIN0H per HBlank-DMA (160 Zeilen, 8 Bit). Der Port merkt
  sich Kreis + Kamera und rechnet ihn für das ganze Bild neu
  (`virtuappu_mode1_ws_win0_override`, Zeilen-Tabelle {links, rechts}); Iris-Radius auf die
  Bilddiagonale skaliert. Gilt nur, solange der DMA noch WIN0H füttert (`port_hdma_dest_overlaps`);
  `sub_0801E104/E120/E1B8/E31C/E49C` und `DisableVBlankDMA` löschen ihn.
  Blenden (Palette/Iris) und das Ausblenden vor einem Gebietswechsel zählen auf der Vita
  nicht mehr als Übergang (vorher 266×160, beim Einzug nach Hyrule-Stadt ~2 s); nur
  `reload_flags`/Scroll 5 und andere Substates fallen zurück.
  Messung Affin-Raum Deepwood 48/20: läuft ohnehin 240×160, 1,4 ms (x86) ≈ Weitsicht-Feld → kein Handlungsbedarf.
  Neue Host-Hooks: `TMC_LIST_DARK=1` (dunkle Räume), `TMC_IRIS_AT=frame` (Iris zu/auf).
- 0.1.14: **Rechteck-Fenster** in der Weitsicht (`virtuappu_mode1_ws_win_rect_override`):
  statische WIN0/WIN1 werden aufs Bild erweitert (Kante 240/160 → Bildrand); Tempel der
  Tropfen, großer Gorone, Lichttür melden das ungekürzte Rechteck (`Port_WsWindow_Rect`,
  gilt solange WINxH/V noch die damals geschriebenen Werte haben). Nur Zeilen-DMA-Formen außer
  den Kreisen fallen noch zurück. Tempel-Räume 60/00, 02, 03, 0b jetzt Weitsicht.
  **Raum-Scroll in der Weitsicht:** `sWsScroll` (Schnappschuss des alten Raums) auf 54×34
  Kacheln vergrößert; zwischen zwei Räumen mit gleicher Weitsicht-Größe bleibt 400×240
  (`keepFullView`, Endpunkt mit `GameplayViewHeight`, Modus wird über den Raumwechsel
  getragen), sonst wie bisher 266×160. Geprüft: 3/3↔3/4 (hoch/runter), Dorf 1/0→1/1 (rechts).
  Bekannt (alt, jetzt kleiner): beim Scroll aus dem Minish-Dorf 1/0→1/1 zeigt der alte
  Raum einige Bilder lang Kacheln des neuen Kachelsatzes.
  `TMC_LIST_ROOMS` zeigt auch die Kartenposition (Nachbarräume finden).

- 0.1.15: **Dreieck-Blende** (`sub_0801E49C`, Boss-Tür/`whiteTriangleEffect`) in der Weitsicht
  (`Port_WsWindow_Triangle`, Radius auf Bilddiagonale skaliert; ohne Parent Bildmitte).
  `sub_0801E31C` (Ellipse) wird nirgends aufgerufen. **Scroll 5** (Grabhöhle, `scroll.c`
  Scroll5Sub2/5): ungeclipptes WIN1-Rechteck gemeldet, Modus und Kamera über den sofortigen
  Gebietswechsel getragen (`Port_WidescreenGameplayMode` bei scrollAction 5). Test:
  `TMC_BOOT=c,0,258,358`, Skript `500 40 / 600 0` (Höhle → Minish-Wald).
  **Scroll zwischen verschieden großen Räumen** bleibt Weitsicht: Größe während des Scrolls
  eingefroren, Endpunkt = Ruheposition im neuen Raum + halbe Größenänderung, beim Freigeben
  Kamera um dieselbe Hälfte verschoben (`sWsScrollResize`) → kein Sprung (KeepZoom zentriert).
  Test: `3,2,a0,20` hoch (400×208→400×240), `3,3,a0,f0` runter. **Dorf-Scroll-Kacheln:**
  `Port_WsTileSet_FreezeScroll` kopiert beim Scroll-Start BG-VRAM + Palette; Schnappschuss-Zellen
  nutzen Kontext 1 (`PORT_WS_TILESET_SCROLL_CTX`), nur in Räumen mit Kachelsatz-Manager.
  Teleport-Prolog: auf dem Host kein weißer Dauerbildschirm (Warp → Fest-Szene, ~100 Frames weiß).
  Neuer Hook `TMC_TRIANGLE_AT=frame[,type2]`.

- 0.1.16: **Verfeinerung (weglassen statt hinzufügen).** Vita-Menü 41 → 29 Zeilen, Seiten
  Bild & Ton / Komfort / Cheats / System, Pergament-/Stein-Farben, Tastenhinweise + Version im Panel,
  Meldungen im Hilfetext-Bereich. Fest an (ohne Schalter): Mehrkern-Bildaufbau, Muscheln 9999,
  Bibliothek, Figuren-Chance, L+R/L+Select; fest aus: L+Kreuz/Kreis, Select-halten-Belegung
  (`ApplyFixedComfort` in `vita_ui.c`, Bitmaske unverändert). Ezlo-Schalter zusammengelegt,
  Bildstil nur Scharf/Pixelgenau (alt „Weich“ → Scharf), Bildrate als Auswahl 60/30,
  Turbo-Regler 2–5 (Config kappte schon immer auf 5), „Rubine auf Maximum“ weg, Teleport eine Zeile,
  „Alle Herzcontainer“. Bestätigung (2. Druck) bei Laden/Titelbild/Beenden. Randsymbole nur in der
  GBA-Ansicht (Rand sonst ~27 px, lagen auf Herzen/R-Knopf), Tippzonen bleiben. Leistungsanzeige
  unten links (~13 px), Turbo als Pille. Einmaliger Start-Hinweis (`hint_seen`).
  Overlay: deutsch (STATUS/KARTE/ITEMS, `SS_LABEL`), Select wechselt die Seite, 3DS-Einstellungsseiten
  (SCREEN/DEVELOPER/RANDOMIZER/UPDATE) für `TMC_VITA` ausgebaut. `tmcvita.ini` schreibt nur noch
  Vita-Schlüssel (3DS-Schalter fest in `port_config_vita.c`). Spielbilder bitgleich (40 Frames),
  Overlay nur an den Reiter-Beschriftungen anders. Menü auf dem Host nicht gerendert (Stub) →
  geprüft per PIL-Nachbau.

- LiveArea/Icon (10.12.2026, nach FSE/Formz-Prinzip): `platform/vita/tools/make_keyart.py --rom <rom>
  [--variant A|B|C|all] [--use A] [--sheets <dir>]` rendert Szenen mit `build-host/tmc_host`
  (Weitsicht, `hide_top_hud=1`, Link per Skript zur Kamera gedreht, `[player] … scr=x,y` liefert
  seine Bildposition), Grading + eigenes Logo (Cinzel Decorative, OFL, `tools/fonts/`).
  A = Minish-Wald (Gold/Grün), B = Minish-Dorf/Klee (Blatt/Pink), C = Wolkenspitzen (Weiß/Gold).
  Ausgabe nur nach `sce_sys_local/` (git-ignoriert, Spielgrafik!) – deshalb waren die Bilder nach
  dem Cloud-Neustart weg: bei Bedarf einfach neu erzeugen (ROM nötig). Der VPK-Build stempelt die
  Version auf bg/startup (`tools/stamp_version.py`). Aktiv: **B** (Mikes Wahl, `--use B`).
  `*.py` ist upstream git-ignoriert → neue Skripte mit `git add -f`.

## Offene Punkte (nächste Schritte)
1. ~~Hyrule-Stadt~~ erledigt in 0.1.10 (auf der Vita noch von Mike zu bestätigen).
2. **Pausemenü-Status:** halb verdecktes Element (Symbol + Ziffern) unter „SPEICHERN“ unten
   rechts, halb unter der Beschreibungsleiste. Mit Mikes Spielstand auf dem Host nicht sichtbar.
3. ~~Ansicht-Auswahl~~ erledigt in 0.1.10: Menü „Ansicht: GBA / Breitbild / Weitsicht“
   (ini-Schlüssel unverändert `widescreen`/`full_view`), frische Installation = Weitsicht.
4. ~~Iris/dunkle Räume, Blenden~~ (0.1.13), ~~Rechteck-Fenster, Raum-Scroll~~ (0.1.14).
   Rest (0.1.15 erledigt): alles umgesetzt; Ellipse `sub_0801E31C` ungenutzt.
   Mögliche Restfehler beim Raumscroll mit Kachelsatz-Kontexten im alten Raum (Zellen, die
   vor dem Scroll per Kontext gezeigt wurden, nutzen im Schnappschuss den VRAM-Stand).
5. Bekannt, nicht Vita-spezifisch: Teleport-Cheat nach Hyrule-Stadt im Prolog → weißer
   Bildschirm (auf dem Host nicht nachstellbar, Mikes Quick-State nötig); `ResolveRomPtr … outside ROM` beim Übergang Hyrule-Stadt → Festival (harmlos);
   Räume 67/04 und 8a/02 stürzen nur per Debug-Warp ab.

## Weitere Doku
Ausführlichere Notizen liegen im claude.ai-Projekt „3ds/psp/vita modding“
(`minish-cap-vita/technik.md`). Diese Datei hier ist der maßgebliche Einstieg für Claude Code.
