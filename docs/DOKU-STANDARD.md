# Doku-Standard

Nach diesen Regeln ist die ganze VanNode-Doku gebaut: README, Website und die README jedes Geräts. Ziel ist ein roter Faden: Wer liest, weiß immer, wo er steht, was als Nächstes kommt und wo ein Thema **genau einmal** steht.

`tools/docs/check_docs.py` prüft die Regeln (lokal und in der CI). Vorlage für Geräte: [`docs/_vorlagen/geraet-README.md`](_vorlagen/geraet-README.md).

## 1. Der Leseweg

Die Doku folgt einem Weg in sieben Stationen. Jede Seite gehört zu genau einer Station und verweist am Ende auf die nächste.

| # | Station | Frage der Leserin / des Lesers | Seite(n) |
| --- | --- | --- | --- |
| 1 | **Entdecken** | Was ist VanNode, brauche ich das? | `README.md`, Website-Start `docs/index.md` |
| 2 | **Loslegen** | Wie bekomme ich mein erstes Gerät zum Laufen? | `docs/start.md` → `docs/flasher.md` → `docs/einrichten.md` |
| 3 | **Geräte** | Was kann dieses Gerät, wie schließe ich es an? | `firmware/<gerät>/README.md` (Website: `geraete/<gerät>.html`) |
| 4 | **Betrieb** | Was haben alle Geräte gemeinsam (Update, Sicherung, Login …)? | `docs/betrieb.md` |
| 5 | **Selbst bauen** | Wie kompiliere ich selbst, mit eigenen Einstellungen? | `docs/ARDUINO.md` |
| 6 | **Referenz** | Welches Topic, welche Datei, welches Board? | `docs/TOPICS.md`, Tabellen in `einrichten.md` und `ARDUINO.md` |
| 7 | **Mitentwickeln** | Wie baue ich ein neues Gerät, wie entsteht ein Release? | `docs/entwickeln.md`, `firmware/_template/ANLEITUNG.md`, `tools/*/README.md` |

Dazu, außerhalb des Wegs: **Häufige Fragen** (`docs/fragen.md`, nur kurze Antworten mit Link auf die Stelle, an der es ausführlich steht) und **Rechtliches** (Haftungsausschluss, Marken, Lizenz in `README.md` und `NOTICE.md`, unverändert).

## 2. Jedes Thema an genau einer Stelle

Steht ein Thema hier, wird es überall sonst nur **verlinkt**, nicht wiederholt (höchstens ein Satz Zusammenfassung).

| Thema | Einzige Stelle |
| --- | --- |
| Was ist VanNode, Prinzipien, Geräteübersicht | `README.md` |
| Erstes Gerät Schritt für Schritt | `docs/start.md` |
| Flashen (Web-Flasher, `-full.bin` vs. `.bin`, esptool, Flash Download Tool) | `docs/flasher.md` |
| Setup-WLAN, Werkspasswörter, Login ab Werk, Login vergessen (`noauth`) | `docs/einrichten.md` |
| Update im Browser, Prüfung, Rückfall, Ereignisse, Aussperr-Schutz, Sicherung, Werkseinstellungen, Uhrzeit, Ersatz-Broker, Sprache der Seite, Home Assistant allgemein | `docs/betrieb.md` |
| Warnungen und Pushover | `firmware/display/README.md` |
| Arduino IDE, Board-Pakete, Bibliotheken, `config_local.h`, LittleFS, `build.py`, Upload-Probleme | `docs/ARDUINO.md` |
| MQTT-Schema und **alle** Topics | `docs/TOPICS.md` |
| Release-Dateinamen, Tags, Bundle, Mockups erzeugen, Sprachdateien, neues Gerät, gemeinsamer Code, Herkunft | `docs/entwickeln.md` |
| Fremde Teile und ihre Lizenzen | `NOTICE.md` |
| Haftungsausschluss, Marken, Lizenz | `README.md` (Abschnitte bleiben wörtlich erhalten) |
| Änderungen je Version | `firmware/<gerät>/CHANGELOG.md` |

## 3. Seitentypen

| Typ | Wofür | Aufbau |
| --- | --- | --- |
| **Wegweiser** | `README.md`, `docs/index.md` | kurz; sagt, was es gibt, und führt weiter. Keine Anleitungen. |
| **Anleitung** | `start`, `flasher`, `einrichten` | nummerierte Schritte, eine Sache pro Schritt, endet mit „Weiter: …“ |
| **Gerät** | `firmware/<gerät>/README.md` | feste Gliederung, siehe 4. |
| **Thema** | `betrieb`, `ARDUINO`, `entwickeln` | ein Abschnitt (`##`) je Thema, gilt für alle Geräte; Unterschiede als Tabelle Gerät → Wert |
| **Referenz** | `TOPICS` | Tabellen zum Nachschlagen, kein Fließtext |

Jede Seite der Website (`docs/*.md`) beginnt mit Front Matter (`title:`) und einem `# Titel`.

## 4. Geräte-README

Jede Geräte-README hat **dieselbe Gliederung in derselben Reihenfolge**. Abschnitte mit * sind Pflicht, die anderen kommen nur, wenn es etwas zu sagen gibt.

```text
# <Name>-Node – <was es tut, kurz>
> **Achtung:** … (Haftungs-Hinweis, Pflicht, vor allem anderen)
<!-- vannode-doc: device -->
Steckbrief (Tabelle)
Ein Absatz: wofür ist das Gerät da?

## Funktionen *      was es kann, als Liste
## Hardware *        Boards, Teile, Verdrahtung (### je Variante)
## Einrichten *      nur, was für dieses Gerät gilt; Allgemeines: Link auf einrichten
## Bedienung         Web-Oberfläche und gerätetypische Themen (### je Thema)
## MQTT *            Basis-Topic, Besonderheiten, Link auf TOPICS.md
## Fehlersuche       Probleme, serielle Befehle, Diagnose
## Selbst bauen *    Sketch-Ordner, Board, Besonderheiten; Allgemeines: Link auf ARDUINO.md
## Technik           Aufbau des Codes, Protokoll, Tests, Plugins schreiben
## Lizenz *          Kurztext + fremde Teile kurz, Link auf NOTICE.md
```

**Steckbrief** direkt unter dem Marker, immer diese Zeilen in dieser Reihenfolge:

```markdown
| | |
| --- | --- |
| **Hardware** | ESP32-C3 Super Mini + … |
| **Status** | stabil |
| **Basis-Topic** | `camper/<gerät>` |
| **Setup-WLAN** | `<Gerät>-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/<gerät>.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |
```

`Hardware` nennt die Hauptbauteile und **jedes Board, für das es fertige Firmware gibt** (Ziele in `build.yml`); Teile, Pins und Verdrahtung stehen im Abschnitt *Hardware*. Die Geräteübersicht der Website zeigt diese Zeile.

`Status` ist eins von: **stabil** (läuft im Alltag), **im Test** (fertig, wartet auf Rückmeldung), **experimentell** (Teile fehlen oder ungetestet). Ein Gerät ohne Web-Oberfläche schreibt bei *Mockup* „–“.

**Viel Bedienung:** Wird *Bedienung* sehr lang (wie beim Display), kommen die Themen als eigene Seiten nach `firmware/<gerät>/doku/<thema>.md` (Titel `# <Name>-Node: <Thema>`, erste Zeile ein Link zurück auf die README). Der Abschnitt *Bedienung* der README ist dann eine Tabelle Seite → Inhalt. Die Website zeigt sie unter `geraete/<gerät>/<thema>.html`.

**Nicht** in die Geräte-README (steht zentral, siehe 2.): *Sicheres Update*, *Updates ohne USB*, *Absicherung gegen Aussperren*, *Web-Login*, *Fertige Firmware*, *Versionen*-Tabelle, *Sprache der Webseite*, allgemeine Arduino-Einrichtung. Gibt es beim Gerät eine Abweichung (z. B. kein serieller Monitor), steht sie als ein Satz im passenden Abschnitt.

## 5. Schreibregeln

- **Deutsch**, Du-Form, kurze Sätze. Code-Kommentare bleiben Englisch.
- **Begriffe einheitlich:** *Node* ist ein ESP mit VanNode-Firmware (als Name `temp-node`, auf seiner eigenen Webseite und in seiner Doku auch *Gerät*). In allem, was mehrere Nodes auflistet (Display, *Topics der Nodes*), heißt er immer *Node*; *Gerät* ist dort das, was an einem Node hängt oder von anderen kommt (Bluetooth-Batterie, ESPHome, Tasmota). Weiter: *Web-Oberfläche*, *Setup-WLAN*, *Broker*, *Display* (Wandpanel), *Pocket-Node*, *Werkseinstellungen*, *Update*.
- Gerätenamen generisch, keine persönlichen Daten (Fahrzeug, Orte, Namen).
- Pfade, Topics, Dateien, Befehle in `Code`, Bedienelemente der Oberfläche *kursiv* (*Einstellungen → Verbindung*).
- **Reiter der Web-Oberflächen** heißen überall *Live · eigene Reiter · Verbindung · Einstellungen · Debug* ([Betrieb](betrieb.md#web-oberfläche)); WLAN und MQTT stehen zusammen unter *Verbindung*; nicht „WiFi“ und nicht „System“ schreiben.
- Links **relativ** innerhalb des Repos (`../../docs/TOPICS.md`), damit sie auf GitHub und auf der Website funktionieren. Auf Abschnitte mit Anker verlinken, nicht „siehe oben“.
- Keine Versionsnummern im Fließtext („seit 2.31“, „früher …“); Versionen stehen im CHANGELOG. Hinweise für den Umstieg von alten Versionen gebündelt unter *Einrichten → Umstieg …*.
- Hersteller-Protokolle neutral beschreiben, Herkunft nur über `NOTICE.md`.
- Bilder unter `docs/bilder/` (Website) oder `firmware/<gerät>/…`.

## 6. Website

Die Website (GitHub Pages aus `docs/`) **ist** die Doku. `tools/docs/site.py` holt beim Bauen die Geräte-READMEs als `geraete/<gerät>.html` und eine Geräteübersicht `geraete/index.html` aus den Steckbriefen dazu (nicht von Hand anlegen, `docs/geraete/` ist ignoriert). Der Doku-Standard selbst ist nur für Mitmacher und steht nicht auf der Website (in `_config.yml` ausgeschlossen, verlinkt unter *Häufige Fragen*). Die **Node-Listen der README** und die **Node-Karten der Startseite** erzeugt `tools/docs/devices.py` aus den Steckbriefen (zwischen `<!-- devices:start -->` und `<!-- devices:end -->`, sortiert nach Status, nicht von Hand ändern; die CI prüft mit `--check`). Die Bilder der Web-Oberflächen (`docs/bilder/geraete/`, `docs/bilder/startseite.png`) macht `tools/docs/screens.py` aus den Mockups, die Bilder des Wandpanels `tools/panel/panel.py`, die des Pocket-Node `tools/panel/pocket.py`. Display und Pocket stehen in den Listen oben unter *Displays*; ihre Karten zeigen den Bildschirm (`<node>-panel.png`), nicht die Webseite. Die Navigation folgt dem Leseweg: *Loslegen · Nodes · Betrieb · Selbst bauen · Entwickeln · Fragen*.

## 7. Prüfen

```bash
python3 tools/docs/check_docs.py            # Geräte mit Marker + alle Links
python3 tools/docs/check_docs.py --strict   # auch: jede Geräte-README hat den Marker (so läuft es in der CI)
```

Geprüft werden: Titelform, Haftungs-Hinweis, Marker, Steckbrief (jedes Build-Ziel aus `build.yml` steht unter *Hardware*), Reihenfolge und Pflicht-Abschnitte, verbotene Abschnitte, Basis-Topic in `docs/TOPICS.md`, und dass jeder relative Link in allen Markdown-Dateien auf eine vorhandene Datei zeigt.
