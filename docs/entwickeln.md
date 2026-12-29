---
title: Entwickeln
---

<a class="back" href="index.html">← Startseite</a>

# Entwickeln

Für alle, die an VanNode mitbauen: neues Gerät, gemeinsamer Code, Releases, Mockups und Werkzeuge. Selbst kompilieren und flashen steht in [Selbst bauen](ARDUINO.md), die Regeln für die Doku im [Doku-Standard](DOKU-STANDARD.md).

## Aufbau des Repos

| Pfad | Inhalt |
| --- | --- |
| `firmware/<gerät>/` | ein Gerät: README, CHANGELOG, Sketch im Unterordner mit dem Namen der `.ino` (z. B. `camper_temp/`, Heizung `truma_heater/`) |
| `firmware/_common/` | Original der gemeinsamen Quellen, verteilt auf alle Geräte ([README](../firmware/_common/README.md)) |
| `firmware/_template/` | lauffähiges Muster-Gerät für neue Geräte |
| `docs/` | Website und gemeinsame Doku, `docs/TOPICS.md` ist die einzige vollständige Topic-Liste |
| `tools/` | Werkzeuge (siehe unten) |
| `.github/workflows/` | `build.yml` baut und prüft alles, `pages.yml` baut die Website |

Gebaut wird nur mit Arduino (IDE oder `arduino-cli`). PlatformIO gibt es nur beim Bluetooth-Gateway `firmware/omg`, weil OpenMQTTGateway ein fremdes PlatformIO-Projekt ist.

## Neues Gerät

[`firmware/_template`](../firmware/_template) ist ein lauffähiges Muster-Gerät mit allem Gemeinsamen (WLAN mit Setup-WLAN, Web-Oberfläche, Einstellungen, MQTT mit Home-Assistant-Discovery, Updates ohne USB). Ein Befehl kopiert es als neues Gerät, danach füllst du nur noch den Sensor-Teil (`sensor.cpp`). Anleitung: [`firmware/_template/ANLEITUNG.md`](../firmware/_template/ANLEITUNG.md).

```bash
python firmware/_template/tools/new_device.py waste "Abwasser"
```

Die README des neuen Geräts folgt der Vorlage aus dem [Doku-Standard](DOKU-STANDARD.md#4-geräte-readme).

Damit das Gerät überall auftaucht: Setup-WLAN in [`docs/einrichten.md`](einrichten.md), Abschnitt in [`docs/TOPICS.md`](TOPICS.md), Eintrag in `NODES` von `tools/docs/graphic.py`, dann die erzeugten Teile neu bauen:

```bash
python3 tools/docs/devices.py      # Gerätetabelle der README, Karten der Startseite (aus dem Steckbrief)
python3 tools/docs/graphic.py      # Grafik im Camper
python3 tools/mockups/make_mockups.py && python3 tools/docs/screens.py   # Mockup und Bild der Web-Oberfläche (venv, siehe screens.py)
```

## Gemeinsamer Code

Dateien, die mehrere Geräte nutzen, liegen als Original in `firmware/_common/` und als Kopie in jedem Sketch-Ordner, damit jeder Sketch für sich allein kompiliert. Nur das Original ändern, dann `python3 tools/common/sync_common.py`. Die CI bricht ab, wenn eine Kopie abweicht. Details: [`firmware/_common/README.md`](../firmware/_common/README.md).

## Releases

Jeder Push baut alle Geräte per GitHub Actions ([`build.yml`](../.github/workflows/build.yml)); die `.bin` liegt beim jeweiligen Lauf im Reiter **Actions**. Lokal genauso bauen: [`tools/arduino/build.py`](../tools/arduino/README.md).

**Ein Gerät:** Ein Release entsteht mit einem Tag `<gerät>-v<version>`:

```bash
git tag temp-v1.1.0
git push origin temp-v1.1.0
```

Vorher `FW_VERSION` erhöhen und oben in `firmware/<gerät>/CHANGELOG.md` eine Zeile für die Version schreiben – sie wird der Text des Releases. Passt der Tag nicht zur `FW_VERSION` oder fehlt die Zeile, bricht die CI vor dem Bauen ab (`tools/release/check.py`). Alles vorab prüfen und die Befehle ausgeben lassen:

```bash
python3 tools/release/release.py temp
```

Gebaut wird dann nur dieses Gerät. Bei temp, tanklevel, level, maxxfan, ble, battery und powerstation liegt die Web-Oberfläche außerdem als `data/index.html.gz` im Sketch-Ordner; sie hängt als `<gerät>-node-web-v<version>.html.gz` (und `-web-en-`) mit am Release, dazu je Sprache eine Sprachdatei `<gerät>-node-lang-<xx>-v<version>.json.gz`.

**Dateinamen:** Jedes Gerät heißt `<gerät>-node` – Hostname (`temp-node.local`), Setup-WLAN (`Temp-Node-XXXXXX`) und Release-Datei (`temp-node-esp32c3-v1.4.2.bin`, für die Erstinstallation `…-full.bin`). Die MQTT-Topics bleiben `camper/<gerät>/…`, die Home-Assistant-IDs bleiben gleich.

**Alle Geräte (Bundle):** Ein Tag `bundle-v<version>` baut alle Geräte und legt ein Release mit den Dateien an, die in [`.github/bundle.txt`](../.github/bundle.txt) stehen (ein Gerät mit Ziel pro Zeile, z. B. `heater esp32`). Was gebaut wird, aber bewusst nicht ins Paket soll, steht dort als `# skip: <gerät> <ziel>`. Dazu kommen die Webseiten, eine Tabelle mit allen Versionen und alles zusammen als **eine ZIP-Datei** `vannode-<version>.zip` (mit `LICENSE` und `NOTICE.md`).

```bash
git tag bundle-v2026.11.07
git push origin bundle-v2026.11.07
```

**Web-Flasher:** Die Website nimmt die `-full.bin` des neuesten Releases jedes Geräts ([`pages.yml`](../.github/workflows/pages.yml), `tools/release/flasher.py`).

## Web-Oberflächen und Mockups

Quelle der Web-Oberfläche ist `web/index.html` im Geräteordner, packen mit `python3 tools/web/pack_web.py <gerät>` ([Selbst bauen](ARDUINO.md#web-oberfläche-ändern)).

Unter [`docs/mockups/`](mockups/index.html) liegt von jeder Web-Oberfläche ein klickbares Mockup: die echte Seite aus der Firmware mit simulierten Daten. Knöpfe, Einstellungen, Speichern und Upload reagieren wie am Gerät, es wird aber nichts gesendet. Der Designentwurf, nach dem sich alle Seiten richten (Farben, Schrift, Symbole, Bausteine), liegt in [`docs/mockups/design/`](mockups/design/system.html). Nach Änderungen an einer Web-Oberfläche neu erzeugen (nur Python-Standardbibliothek):

```bash
python3 tools/mockups/make_mockups.py
```

Beispieldaten und simuliertes Verhalten stehen je Gerät in `tools/mockups/mock/<gerät>.js`, der gemeinsame Teil in `core.js`. Bei einem neuen Gerät dort eine Datei anlegen und es in `make_mockups.py` eintragen.

## Sprachdateien

Die Seiten sind auf Deutsch geschrieben; übersetzt wird im Browser (`firmware/_common/web/vannode-i18n.js`) mit Wörterbüchern „deutscher Text → Übersetzung“ (`*` steht für beliebigen Text). Die deutsche Seite in `data/` hat kein Wörterbuch; die Sprache kommt als eigene Datei dazu, die das Gerät als `/lang.json.gz` speichert und unter `/lang.json` ausliefert (`firmware/_common/langfile.h`).

| Sprache | Wörterbuch |
| --- | --- |
| Englisch | `vnI18nAdd('en', {...})`-Blöcke in `web/index.html` des Geräts und in den gemeinsamen Bausteinen (auch für die englische Seite und die eingebetteten Seiten von display und heater) |
| weitere | `i18n/<xx>/common.json` (gemeinsame Karten) und `i18n/<xx>/<gerät>.json`, jeweils ein JSON-Objekt aus Texten; ble, battery und powerstation teilen sich eine Seite und damit `ble.json` (vorhanden: `fr`, `nl`) |

Eine Sprachdatei bauen:

```bash
python3 tools/web/pack_lang.py en temp      # -> temp-node-lang-en-v<version>.json.gz
python3 tools/web/pack_lang.py --check      # alle Wörterbücher lesbar (CI), nennt fehlende Übersetzungen
```

Kommt eine neue Sprache dazu, ihren Code auch in `LANGS` in `firmware/display/camper_display/fwhub.cpp` eintragen, sonst holt das Display ihre Datei beim Update nicht mit.

Die CI legt jedem Geräte-Release mit Web-Oberfläche je Sprache eine Datei bei, das Bundle ebenso. display und heater bekommen keine, ihre Seite steckt mit Deutsch und Englisch in der Firmware.

## Werkzeuge

| Werkzeug | Wofür |
| --- | --- |
| [`tools/emulator`](../tools/emulator/README.md) | lokale Webseite, die die Topics aller Geräte, des Routers und von Zigbee mit änderbaren Werten sendet, mit Szenarien – Displays ohne Fahrzeug testen |
| [`tools/mqtt`](../tools/mqtt/README.md) | Simulator, Recorder und Aufräumen am Broker |
| [`tools/arduino`](../tools/arduino/README.md) | bauen und flashen mit `arduino-cli` wie die CI |
| `tools/release` | Prüfungen, Release-Befehle, Bundle, Release-Text |
| `tools/docs` | `check_arduino.py` (Versionen in `ARDUINO.md`), `check_docs.py` (Doku-Standard), `site.py` (Geräteseiten der Website), `graphic.py` (Grafik `docs/bilder/vannode-camper.svg`), `devices.py` (Gerätelisten aus den Steckbriefen), `screens.py` (Bilder der Web-Oberflächen aus den Mockups, braucht Playwright in einer venv) |
| `tools/panel` | `panel.py` zeichnet die Seiten des Wandpanels am PC mit der echten Oberfläche (LVGL) und Beispieldaten: die Bilder in der Display-README, oder mit `--page` eine einzelne Seite zum Prüfen (braucht g++ und Pillow). `pocket.py` macht dasselbe für den Pocket-Node (dazu ein Klon von M5GFX) |

## Nur ein Gerät nachbauen

Jedes Gerät steht für sich. Wer nicht das ganze Repo laden will:

```bash
git clone --filter=blob:none --sparse https://github.com/hflocki/vannode.git
cd vannode
git sparse-checkout set firmware/temp
```

## Herkunft

Die Grundidee gibt es seit 2023, zuerst nur lokal im eigenen Camper. Ab Mitte 2026 wurden die einzelnen Projekte zu VanNode zusammengezogen. Die Geräte waren vorher einzelne Repos (`camper-tanklevel`, `camper-temp`, `camper-heater`, `camper-maxxfan`, `camper-display`, `m5core2-roadbuddy`, `camper_toolbox`). Sie wurden hierher übernommen; die alten Repos sind archiviert. `firmware/battery` war von ble 2.0 bis 2.4 Teil von `firmware/ble` und hat seit 2.5.0 wieder eine eigene Firmware.
