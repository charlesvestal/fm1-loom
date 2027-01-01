# FM-1 Drift: Projektdatei

Eigene Firmware für den M-VAVE FM-1 auf Basis von [LOOM-8](https://github.com/charlesvestal/fm1-loom).
Stand: 1. Januar 2027. Diese Datei zuerst lesen, wenn eine neue Unterhaltung oder ein neues Werkzeug hier weiterarbeitet.

## Ziel (Marcus' Notizen)

**Generell**
- 8 Spuren, eine davon für das Drum-Kit, die übrigen für Sounds verschiedenster Art
- Groove mit Analog- oder TB-303-Acid-Sound
- Flächen mit Pads über Wavetable-Synth
- Chords mit Echo über Analog-Synths

**Drum-Kit:** einfach im Sequencer editierbar, austauschbare Sounds je Element.

**Display:** Ausgabe immer übersichtlich, weil das Display klein ist (240 x 240).

**Automation**
- Generative Einflüsse auf Melodien oder Grooves über eine Art Random-Funktion, die nicht zu extrem vom aktuellen
  Stand abweicht
- Änderungen sind immer harmonisch
- Übergreifende Spuren oder Möglichkeiten, die Sound oder Noten harmonisch transponieren

## Was LOOM-8 davon schon kann

| Notiz | In LOOM-8 |
|---|---|
| 8 Spuren, Drum-Kit | 8 frei belegbare Spuren, Kit auf T1 |
| 303 / Analog | Engines `acid` und `knit` |
| Wavetable-Flächen | Engine `jacquard` |
| Chords mit Echo | Akkorde pro Step, tempo-synchrones Delay (passende Presets fehlen noch) |
| Austauschbare Drum-Sounds | je Taste ein Modell wählbar |
| Harmonisch transponieren | Conductor-Spur |
| Sanfte, harmonische Zufallsvariation | **fehlte: das ist Drift** |
| Übersichtliches Display | **offen: Bedienung vereinfachen** |

## Was in diesem Zweig neu ist

**Drift** (`app/seq/seq.c`, `seq.h`; Menü in `app/pages.c`, `app/ui.c`; Texte in `tools/gen_cards.py`)
- Variiert ein Pattern beim Abspielen, immer vom Geschriebenen aus. Es läuft also nie davon.
- Melodie: bei 100 % ändern sich rund 30 % der Noten, bei 40 % rund 12 %. Betonte Schläge gehen auf Akkordtöne, sonst auf
  Töne der Conductor-Tonleiter. Der erste Schritt bleibt. Bei Akkorden bewegt sich nur der oberste Ton.
- Passt das Pattern nicht zur Conductor-Tonart, nutzt Drift nur die Töne, die im Pattern vorkommen.
- Drums: Kick, Snare und Clap bleiben. Hi-Hat, Shaker und Conga variieren, dazu leise Ghost-Snares.
- Drum-Player Ghost und Fill (neu aus LOOM-8) laufen zusammen mit Drift: kein Schlag doppelt. Treffer, die Drift hinzufügt,
  ändern nicht, wie laut ein Fill oder Ghost spielt. Echo und Harmony arbeiten mit den Noten, die Drift gerade spielt.
- Ausgenommen: Slice-Spuren, Spuren mit Random-Player und die Spur, aus der die Conductor-Akkorde kommen.
- Bedienung: SEQ, dann SEL. Ganz oben: DRIFT, NEW DRIFT EVERY, NEW DRIFT NOW, KEEP DRIFT. Ändern mit ALGORITHM, Zeile
  mit SELECT. KEEP DRIFT schreibt die Variation ins Pattern, HOME + REC macht es rückgängig.

**Startanimation** (`app/boot_anim.c`): Acht Saiten in den Farben der acht Spuren schwingen und setzen sich zu DRIFT
zusammen, darunter „by mace“. Dauert 3 Sekunden; jede Taste und jeder Regler beendet sie sofort. Der Start wird nicht
verzögert. Im Simulator läuft sie nur auf den Befehl `bootanim` (Test: `tests/scenarios/bootanim.xy`).

**FM-1 als Bedienfeld der Browser-Version** (`app/web/emu/app.js`)
- Mit der Firmware [RemoteFM1](https://github.com/Quixotic7/RemoteFM1): alle Tasten, Drehregler und MASTER, Bild und
  Lichter zurück zum Gerät. Ton kommt aus dem Computer.
- Entwicklungs-Versionen mit Live Mirror: dasselbe ohne Bild. Andere Firmwares: nur die Klaviertasten.

**Startfehler der Browser-Version behoben** (`tools/emu_page.py`): Der Kern brach beim Start oft ab, weil die Abfrage der
Umgebungsvariablen zufällige Werte bekam. Der Fehler steckt auch im Original (Stand b4e1893).

**Browser-Version als eine Datei** (`tools/single_page.py`), per Doppelklick in Chrome zu öffnen.

## Bauen

Nach dem Klonen: `git submodule update --init --recursive`.

### Browser-Version
Braucht Python 3 mit Pillow (mit raqm), numpy und fonttools sowie Zig.

```
base/tools/setup_toolchain.sh --only zig
./build.sh --web
python3 tools/single_page.py FM1-Drift.html "LOOM-8 Drift"
```

Gibt es für den Rechner kein fertiges Zig-Paket (Linux auf ARM): `pip install ziglang==0.17.0` und die Umgebungsvariable
`ZIG` auf die Datei `zig` in diesem Paket setzen.

### Geräte-Fassung
1. **Compiler:** pi32v2-llvm 23.1.8-4 von <https://github.com/jvitkauskas/pi32v2-llvm/releases>, Archiv gegen `SHA256SUMS`
   prüfen, nach `~/.pi32v2-llvm/` entpacken, `~/.pi32v2-llvm/current` darauf zeigen lassen.
2. **upkr:** `cargo install --locked --git https://github.com/exoticorn/upkr --rev a9e56d9d50d1f64cab7590f2c584a12b173e7715 upkr`
3. **Drei Dateien aus JieLis AC79-SDK** (Tag `AC79NN_SDK_V1.2.1_2023-12-13`, gitee.com) unter
   `SDK/cpu/wl82/tools/`: `uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`. Die Prüfsummen stehen in `base/tools/build.py`
   (`SDK_SHA256`). Die Dateien liegen nicht in diesem Repo. Marcus hat sie als `fm1-chip.zip`.
4. **Bauen:** `UPKR=/pfad/zu/upkr ./build.sh --sdk /pfad/zu/SDK --release 0.90`

Ergebnis: `app/build/loom-0.90.fwsc` und `loom-0.90-res.bin`. Immer mit `--release` bauen: Eine Entwicklungs-Version mit
Diagnose kann für den Programmbereich zu groß sein. Die Nummer 0.90 ist selbst vergeben, keine offizielle Version.

Gemessen am 1. Januar 2027:

| | LOOM-8 (abd6a6f) | mit Drift | Grenze |
|---|---|---|---|
| Programm | 558.624 B | 560.996 B | rund 598.000 B |
| Arbeitsspeicher | 483.928 B | 483.960 B | 487.168 B, davon 1.520 B Reserve |

**Der Arbeitsspeicher ist die enge Stelle:** rund 1,7 KB sind noch nutzbar.

### Aufspielen
`base/tools/fm1_install.py loom-0.90.fwsc` (braucht `mido` und `python-rtmidi`), die `-res.bin` muss daneben liegen.
`--info` zeigt nur, was auf dem Gerät läuft.

## Testen

- `sh tests/host/seq_test.sh`: Sequencer, mit eigenem Drift-Test
- `tests/scenarios/drift.xy`: Bedienung von Drift im Simulator (`./build.sh --host`)
- Update-Ablauf: `base/tests/ota_test.c`, `ldr_test.c`, `boot_pack_test.sh`
- 12 Szenarien schlugen in unserer Umgebung auch ohne unsere Änderungen fehl (unter anderem `samples`, `slicespage`,
  `upload`). Das sind keine Drift-Fehler.

| Stand | Ergebnis |
|---|---|
| Browser-Version | Start 30 von 30 Mal (vorher 5 von 12) |
| Bedienung über den echten FM-1 | von Marcus bestätigt |
| Geräte-Fassung | gebaut, Update nur simuliert, **noch nie auf einem echten FM-1 gelaufen** |

## Arbeitsregeln

1. Neues zuerst im Browser testen, nur gute Zwischenstände aufs Gerät.
2. Auf den FM-1 wird nur nach ausdrücklichem Ja von Marcus aufgespielt. Vorher Projekte sichern.
3. Ein misslungenes Aufspielen kann das Gerät lahmlegen. Für die Rettung ohne Öffnen braucht es einen kleinen Dongle
   (z. B. FM-1 Transporter).
4. Lizenz: Die Firmware als Ganzes ist GPL-3.0 (siehe `LICENSING.md`). Wer sie weitergibt, muss den Quellcode mitgeben.
5. Keine Schlüssel oder Passwörter ins Repo.

## Nächste Schritte

1. Geräte-Fassung auf dem FM-1 testen: Drift auf mehreren Spuren auf 100 %, auf Knackser und Aussetzer achten
2. Rückmeldung zum Klang: zu zahm, zu wild oder richtig?
3. Erledigt am 1. Januar 2027: Änderungen aus LOOM-8 bis abd6a6f übernommen (38 Commits)
4. Drift-Einstellung mit dem Projekt speichern (geht bisher beim Ausschalten verloren)
5. Anschlagstärke vom FM-1 an die Browser-Version übertragen
6. Bedienung und Display vereinfachen
7. Presets für Analog-Chords mit Echo und Wavetable-Flächen
8. Browser-Tests (simulierter FM-1) ins Repo übernehmen
