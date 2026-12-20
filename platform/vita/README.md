# The Minish Cap – PS Vita Port

Native PS-Vita-Fassung von *The Legend of Zelda: The Minish Cap* (GBA, 2004).
Kein Emulator: Das Spiel läuft als ARM-Code direkt auf der Vita.

Aufgebaut auf:
- [zeldaret/tmc](https://github.com/zeldaret/tmc) – die vollständige Decompilation
- [Project Picori](https://github.com/999sian/tmc) – native Engine, Breitbild, Reborn-Komfortfunktionen
- [The Minish Cap 3DS](https://github.com/EstebanPdN/zelda-tmc-3ds) – 32-Bit-ARM-Basis, EU-Unterstützung, Karten-/Status-Bildschirm

Lizenz: GPL-3.0 wie die Vorlagen. **Kein ROM enthalten.**

## Installation

1. `TheMinishCap_Vita_x.y.z.vpk` mit VitaShell installieren.
2. Dein eigenes ROM nach `ux0:data/tmc/` kopieren. Der Dateiname ist egal (Endung `.gba`).
   - Europa (DE/EN/FR/ES/IT): SHA-1 `cff199b36ff173fb6faf152653d1bccf87c26fb7` (empfohlen)
   - USA: SHA-1 `b4bd50e4131b027c334547b4524e2dbbd4227130`
3. Starten. Die Sprache stellst du im Dateiauswahl-Bildschirm unter „Language“ ein.

Im selben Ordner liegen danach `tmcvita.ini` (Einstellungen), der Spielstand
(`tmc_eu.sav`, kompatibel mit mGBA/VBA) und `minishcap-log.txt` (bei Problemen bitte mitschicken).

## Steuerung

| Vita | Funktion |
|---|---|
| Kreuz / Kreis | A / B |
| L / R, Start, Select | wie GBA |
| Steuerkreuz / linker Stick | Bewegen (Stick: 360° möglich) |
| Dreieck / Viereck | Zusatz-Item 1 / 2 |
| Rechter Stick ↑ (halten) | Turbo / Vorspulen |
| Rechter Stick ↓ | Karte & Status (Overlay, Touch-bedienbar) |
| Rechter Stick ← / → | Zusatz-Item 3 / 4 |
| Start + Select | Vita-Menü (Optionen, Komfort, Cheats, Speichern) |
| Touch oben links / oben rechts | Karte / Vita-Menü (Symbole nur in der GBA-Ansicht sichtbar) |
| Rückseite oben links / rechts | Zusatz-Item 3 / 4 (muss im Menü eingeschaltet werden) |
| PS TV: L2/R2, L3, R3 | Zusatz-Item 3/4, Karte, Menü |

Fest eingebaut: L + R legt die Pegasusstiefel, L + Select die Okarina auf Kreuz.

**Zusatz-Items belegen:** Pausemenü öffnen, ein Item markieren und die gewünschte
Taste drücken (Dreieck, Viereck, rechter Stick ← / →, ein Rückseiten-Feld oder
L2/R2 am PS TV).
Die Belegung wird in `ux0:data/tmc/tmc.softslots` gespeichert.

## Karte im Overlay

Die Weltkarte zeigt erst ganz Hyrule. **R** (oder „ZOOM“) wechselt in die Detailkarte:
alle Gebietskarten des Spiels zu einer Karte zusammengesetzt, zwei Zoomstufen (R/L).
Verschieben mit dem Finger, dem Steuerkreuz oder dem linken Stick; ein Tipp auf ein
Gebiet der Gesamtkarte springt direkt dorthin. Noch nicht entdeckte Gebiete bleiben grau.
**Select** wechselt die Seite (Status / Karte / Items), auch ohne Touch (PS TV).
Das Zahnrad unten rechts öffnet das Vita-Menü.

## Vita-Menü

- **Bild & Ton:** Ansicht (GBA / Breitbild / Weitsicht bis 400×240, Standard Weitsicht),
  Bildstil (Scharf / Pixelgenau), Bildrate (60 / 30 FPS), GBA-Farbkorrektur, Lautstärke,
  Leistungsanzeige (unten links: FPS, CPU-Zeit, Akku)
- **Komfort:** 360°-Bewegung, Rückseiten-Touch, Turbo-Faktor (2–5), Text mit Halten vorspulen,
  Weniger Ezlo-Hinweise, Heldenmodus. Immer an (ohne Schalter): Muscheln bis 9999,
  Bibliothek bleibt offen, bessere Figuren-Chance, L+R Stiefel, L+Select Okarina, Bildaufbau auf 3 Kernen.
- **Cheats:** Unendlich Herzen/Rubine/Munition, durch Wände gehen, alle Items, alle Herzcontainer,
  Muscheln maximal, alle Kinsteine, alle Figuren, Minish-Größe, Teleport (Ziel mit ←/→, Kreuz springt)
- **System:** Spielstand speichern, Auto-Speichern, Position merken/laden, zurück zum Titel, beenden.
  Laden, Titelbild und Beenden verlangen einen zweiten Druck auf Kreuz.

Cheats gelten nur für die laufende Sitzung und werden nicht gespeichert.
`tmcvita.ini` enthält seit 0.1.16 nur noch die Vita-Einstellungen; alte 3DS-Schlüssel
werden beim ersten Start entfernt.

## Bauen

```sh
# einmalig: VitaSDK (falls nicht vorhanden)
sudo bash platform/vita/tools/bootstrap_vitasdk.sh
export VITASDK=/usr/local/vitasdk
cd platform/vita
make TARGET=vita vpk        # -> build-vita/TheMinishCap_Vita_<version>.vpk
make TARGET=host            # 32-Bit-Linux-Testbuild (headless, für automatische Tests)
```

Der Host-Build läuft mit `build-host/tmc_host rom.gba <frames> <ausgabeordner> [skript]`
und speichert Einzelbilder (`TMC_DUMP=100,200`). `TMC_BOOT=area,room,x,y` springt direkt ins Spiel.
Das Skript enthält Zeilen `<frame> <tastenmaske-hex>` (Bits wie `TMC_KEY_*` in `common/tmc_platform.h`).

Weitere Test-Schalter: `TMC_LANG=4` (Deutsch), `TMC_CHEAT_ALL=1`, `TMC_AUDIO_SYNC=1`
(bit-genaues Audio), `TMC_QSAVE_AT` / `TMC_QLOAD_AT` (Quick-State), `TMC_OVERLAY_DUMP=<frame>`,
`TMC_TEXT_DUMP=<textblock>` (Originaltexte aller Sprachen ausgeben),
`TMC_MSG=0x2c25 TMC_MSG_AT=<frame>` (Textbox anzeigen).

### Differentialtest (Vita-Adressen)

Auf der Vita liegt der ganze Speicher über `0x80000000`. Code aus der GBA-Zeit, der
Zeiger als Vorzeichenzahl prüft, verhält sich dort anders. `TARGET=armhost` (gelinkt
auf `0x81000000` wie die Vita) und `TARGET=armlow` (normale Adressen) laufen unter
`qemu-arm`; `tools/difftest.sh` spielt dieselben Eingaben in beiden ab und vergleicht
jedes Bild, den Ton und den Spielstand:

```sh
make TARGET=armhost && make TARGET=armlow
ROM=/pfad/rom.gba tools/difftest.sh walk 900 skript.txt TMC_AUDIO_SYNC=1 TMC_DUMP=300,400,500
```

Wichtig: Der Host-Compiler ist nachsichtiger als die Vita-Toolchain (GCC 15). Vor
jeder Version deshalb immer auch `make TARGET=vita` bauen.

### Renderer-Messungen

`TMC_OLD3DS_PROFILE=1` wählt auf dem Host dasselbe Renderer-Profil wie die Vita
(schnelle exakte Pfade, kleine Tabellen). `TMC_PPU_TIMING=<frame>` misst ab diesem
Frame die Renderzeit (mit `TMC_NOTHREADS=1`) und schreibt `[ppustat]` ins Log; mit
`valgrind --tool=callgrind --toggle-collect=TmcHost_TimedRender` lässt sich genau
dieser Teil profilieren. Die Renderer-Dateien (`port/ppu/src`) werden mit `-O3`
übersetzt (`PPU_OPT`); auf ARM nutzen einige Schleifen NEON, der Host die
gleichwertige C-Fassung. Jede Änderung am Renderer muss Bild für Bild identische
Ausgabe liefern (Host gegen alte Version, `armhost` unter qemu gegen Host).

## Eigene LiveArea-Bilder

Bilder für Icon, LiveArea-Hintergrund und Startkachel kommen aus `sce_sys_local/`
(`icon0.png` 128×128, `livearea/contents/bg.png` 840×500, `livearea/contents/startup.png`
280×158, jeweils PNG mit 8-Bit-Palette). Der Ordner ist von Git ausgenommen, damit
kein fremdes Artwork im Repo landet. Fehlt er, nimmt der Build die Platzhalter aus `sce_sys/`.

Erzeugen (eigene ROM nötig, Host-Build vorher): `python3 tools/make_keyart.py --rom rom.gba
--use B --sheets vorschau/` rendert drei Varianten (A Minish-Wald, B Minish-Dorf, C Wolkenspitzen)
mit eigenem Logo und legt sie in `sce_sys_local/variants/` ab; `--use` wählt die aktive.
Die Versionsnummer wird beim VPK-Bau unten rechts aufgestempelt.

## Log

`ux0:data/tmc/minishcap-log.txt` (vorheriger Start: `minishcap-log_prev.txt`; die alten
`log.txt`/`log_prev.txt` bis 0.1.11 werden beim Start gelöscht) enthält:
- Start: Version, Datum/Uhrzeit, Firmware, Modell, Takt (CPU/Bus/GPU), Akku
  (Stand, Laden, Temperatur, Restzeit), freier Speicher, Einstellungen, ROM.
- Alle 5 Sekunden `[perf]` (FPS, langsame Bilder, Ruckler, Zeiten für
  Logik/Bildaufbau/Ausgabe, Audio, Speicher), `[status]` (Bildgröße, Weitsicht-Fallback,
  Akku, Takt) und `[state]` (Gebiet/Raum/Position/Herzen).
- Sofort: Szenenwechsel `[scene]`, Wechsel der Bildgröße `[view]`, einzelne Ruckler über
  50 ms `[hitch]` (höchstens 5 je 5 s), Menü-/Cheat-Aktionen, Fehler `[fatal]`.
Bei Problemen bitte beide Dateien mitschicken.

## Bekannte Einschränkungen

- **Weitsicht:** zeigt den ganzen Raum, höchstens 400×240, überall mit demselben Zoom.
  Räume kleiner als 400×240 (Häuser, viele Dungeon-Räume) erscheinen mit schwarzem Rand.
  Dunkle Räume (Laterne), Iris-, Dreieck- und Farbblenden, Fenstereffekte (z. B. Tempel
  der Tropfen), das Graben in eine Höhle und das Scrollen in einen Nachbarraum bleiben in
  der Weitsicht. Ist der Nachbarraum anders groß, behält das Bild seine Größe bis zum Ende
  des Scrolls und passt sich dann ohne Sprung an.
- **Bildrate:** Das Spieltempo bleibt immer gleich. Braucht ein Bild länger als 1/60 s,
  wird das nächste nur berechnet, aber nicht gezeichnet (im Log `catchup=`), statt das
  Spiel zu verlangsamen. Wer lieber gleichmäßige 30 FPS hat: **„Bildrate 30 (konstant)“**.
- Teleport-Cheat nach Hyrule-Stadt während des Prologs: Das Spiel zeigt dort das Fest
  (Prolog-Szene, beginnt mit einer weißen Blende). Ein dauerhaft weißer Bildschirm ließ sich
  auf dem PC nicht nachstellen – falls er auftritt, bitte Quick-State + Log schicken.
- Der Build nutzt die USA-Basis mit Laufzeit-Erkennung der EU-ROM (wie der 3DS-Port).
  Einige kleine Details folgen noch der US-Fassung (z. B. eine Kachel in der
  Portal-Nahaufnahme, 4 Pixel Startposition im Wald-Labyrinth des Königstals).
