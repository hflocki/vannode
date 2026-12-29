# iNetX-Node – Heizung am Truma-iNet-X-Panel per Bluetooth anzeigen

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr).

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32 (DevKit oder S3), keine Verkabelung |
| **Status** | experimentell |
| **Basis-Topic** | `camper/inetx` |
| **Setup-WLAN** | `iNetX-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/inetx.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Der Node verbindet sich per Bluetooth mit einem **Truma-iNet-X-Panel** und zeigt die Werte der Heizung, die daran hängt: eine Truma Combi oder eine Alde.

**Diese Version zeigt nur an.** Sie schickt keine Befehle an die Heizung und stellt auch die Uhr des Panels nicht. Bedient wird weiter am Panel. An einem echten Panel ist sie noch nicht getestet.

## Funktionen

- Raumtemperatur, Sollwert, Heizung an/aus, Heizstufe, Wassertemperatur, Warmwasser-Stufe, Gas/Diesel, Heizstab, 230 V, Außentemperatur, Störungscode und der Hinweis *Keine Wärmequelle an* (nur, was Panel und Heizung melden)
- Werte unter den **gemeinsamen Heizungs-Topics** `camper/heater/…`, wie beim [heater-node](../heater/README.md). Das Display zeigt sie auf der Heizungsseite, Home Assistant legt die Entitäten automatisch an
- Koppeln und Kopplung löschen in der Web-Oberfläche
- Log mit den gemeldeten Werten zum Herunterladen, falls etwas nicht stimmt

**Welcher Node für welche Heizung?**

| Im Fahrzeug | Node |
|---|---|
| Truma mit CP Plus | [heater-node](../heater/README.md) |
| Truma mit iNet-X-Panel | inetx-node |
| Alde mit eigenem Bedienteil | [alde-node](../alde/README.md) |
| Alde mit iNet-X-Panel, nur anzeigen | inetx-node |
| Alde mit iNet-X-Panel, anzeigen und schalten | [alde-node](../alde/README.md#anschluss-ble-truma-inet-x-experimentell) mit Anschluss „BLE (Truma iNet X)“ |

Nur **einer** dieser Nodes darf die Heizung unter `camper/heater` melden.

## Hardware

| Teil | Hinweis |
|---|---|
| ESP32 DevKit oder ESP32-S3 | mit Bluetooth LE; ein ESP32-S2 oder ESP8266 geht nicht |
| 5-V-Versorgung | z. B. USB |

Mehr ist nicht nötig. Der ESP muss in Bluetooth-Reichweite des Panels liegen, am besten im selben Raum.

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md).

1. Am Panel (oder in der Truma-App) **„Gerät hinzufügen“** öffnen.
2. In der Web-Oberfläche im Reiter *Panel* auf **Koppeln** drücken. Der Node darf sich jetzt 3 Minuten lang koppeln, ohne PIN. Danach verbindet er sich nach jedem Neustart von selbst.
3. Im Reiter *Live* die Werte mit der Anzeige am Panel vergleichen.
4. Am Display unter *Einstellungen → Sensoren & Topics → Heizung: Steuerung über* den Eintrag **Truma iNet X (inetx-node)** wählen.

Das Panel merkt sich nur wenige Geräte (etwa vier). Ist es voll, dort eines löschen. **Kopplung löschen** entfernt nur die Seite des ESP; am Panel dann ebenfalls löschen.

## Bedienung

| Reiter | Inhalt |
|---|---|
| Live | Werte der Heizung |
| Panel | Stand der Verbindung, *Koppeln*, *Kopplung löschen*, Topic der Heizungswerte, Log |
| Verbindung | WLAN, MQTT-Broker, Access Point |
| Einstellungen | Status, Web-Login, Firmware- & Web-Update, Sicherung, Ereignisse, Neustart, Über VanNode |

## MQTT

Basis-Topic `camper/inetx` nur für den Node selbst (`status`, `info`, `rssi`, `update`). Die Heizungswerte liegen unter `camper/heater/control_status/<key>` (im Reiter *Panel* änderbar). Alle Topics: **[docs/TOPICS.md](../../docs/TOPICS.md#inet-x-panel-camperinetx)**.

Befehle unter `camper/heater/set/…` lehnt der Node ab und meldet das unter `camper/heater/cmd_result`.

## Fehlersuche

| Was | Abhilfe |
|---|---|
| Panel wird nicht gefunden | „Gerät hinzufügen“ am Panel offen lassen, ESP näher ans Panel legen, noch einmal *Koppeln* |
| Koppeln klappt nicht | Am Panel ein altes Gerät löschen, dann *Kopplung löschen* und neu koppeln |
| Nach einem Abbruch keine Verbindung mehr | Panel aus- und einschalten. Kommt das wieder vor, bitte das Log schicken. Zum Testen: `#define INETX_PRIVACY 1` in `config_local.h` (private statt fester Bluetooth-Adresse) und neu koppeln |
| Nach dem Update auf 0.1.1 „Nicht gekoppelt“ | So gewollt, einmal neu koppeln. Den alten Eintrag am Panel vorher löschen |
| Werte fehlen oder sind falsch | *Debug* einschalten, am Panel genau eine Sache ändern, Log herunterladen und mit der Beschreibung schicken |

Das Log enthält keine Zugangsdaten, kann aber Seriennummern der Geräte enthalten. Bitte vor dem Weitergeben durchsehen.

### Serieller Monitor (115200 Baud)

`read` (Werte anzeigen), `pair` (Koppeln erlauben), `noauth` (Web-Login auf Werks-Login zurücksetzen), `help`.

## Selbst bauen

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen, erstes Flashen, LittleFS-Plugin und Hilfe bei Upload-Problemen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

| Einstellung | Wert |
|---|---|
| Sketch | `firmware/inetx/camper_inetx` |
| Board | ESP32 DevKit (Release-Datei `inetx-node-esp32`) oder ESP32-S3 (`inetx-node-esp32s3`, Board *ESP32S3 Dev Module*, USB CDC On Boot an) |
| Zusätzliche Bibliotheken | NimBLE-Arduino 2.5.1 (h2zero) |
| Web-Oberfläche | einmalig über das Upload-Formular (`http://<ip>/` → `data/index.html.gz`) |

## Technik

| Datei | Aufgabe |
|---|---|
| `inetx_proto.*` | Nachrichten des Panels lesen und in Werte übersetzen (ohne Arduino, am PC testbar) |
| `inetx.*` | Bluetooth: Suchen, Koppeln, Anmelden, Themen abonnieren |
| `heater_topics.h` | gemeinsame Heizungs-Topics |

Die drei Teile sind mit dem alde-node gemeinsam und liegen in [`firmware/_common`](../_common/README.md). Tests ohne Panel: `bash firmware/inetx/tests/run.sh`.

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
