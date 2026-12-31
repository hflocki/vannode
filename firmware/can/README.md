# CAN-Node – Fahrzeugdaten vom Karosserie-CAN-Bus mitlesen

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr).

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32-C3 Super Mini, ESP32-S3 oder ESP32 DevKit + CAN-Modul SN65HVD230 (3,3 V) |
| **Status** | experimentell |
| **Basis-Topic** | `camper/can` |
| **Setup-WLAN** | `CAN-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/can.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Der Node hört am **Karosserie-CAN-Bus** des Basisfahrzeugs mit und schickt Kilometerstand, Reichweite, Tank, Tempo, Zündung, Türen und mehr per **MQTT**. Gedacht ist er für **Fiat Ducato, Citroën Jumper und Peugeot Boxer ab 2014** (Baureihe X290).

**Der Node hört nur zu.** Der CAN-Controller läuft im Nur-Hören-Betrieb: Er sendet nichts ins Fahrzeug, auch keine Empfangsbestätigung. Diese Firmware ist mit einer Aufzeichnung aus einem Citroën Jumper geprüft, an einem Fahrzeug noch nicht.

## Funktionen

- **Zahlen:** Kilometerstand, Reichweite, Tank in %, Geschwindigkeit, Drehzahl, Verbrauch, Kühlwasser, Außentemperatur, Bordspannung (ungefähr), Kilometer bis Ölwechsel und Service
- **Zustände:** Zündung, Motor läuft, Handbremse, Rückwärtsgang, Fahrer-, Beifahrer-, Schiebe- und Hecktür, Fahrergurt, Abblendlicht, Fernlicht, Nebelschlussleuchte, Blinker
- Türen, Zündung und Licht gehen sofort raus, Zahlen höchstens alle 5 Sekunden (einstellbar)
- Erkennt selbst, ob er am richtigen Bus hängt, und zeigt es in der Web-Oberfläche an
- Liste aller empfangenen CAN-IDs zum Herunterladen, um andere Fahrzeuge zu vergleichen. Fahrgestellnummer und Wegfahrsperre werden nicht gespeichert und nicht angezeigt
- Home Assistant legt die Entitäten automatisch an

Welche Werte ankommen, hängt vom Fahrzeug ab. Beim Ducato vor 2014 (X250) sind die Kennungen anders, dort zeigt der Node *unbekanntes Fahrzeug*.

> **Nicht für Sicherheitsfunktionen.** Etwa eine Minute nach „Zündung aus“ schläft der Bus. Türen und Licht behalten dann den letzten Wert, bis der Bus wieder aufwacht. Als Alarmkontakt taugen sie nicht.

## Hardware

| Teil | Hinweis |
|---|---|
| ESP32-C3 Super Mini, ESP32-S3 oder ESP32 DevKit | der CAN-Controller ist im Chip |
| CAN-Modul mit **SN65HVD230**, 3,3 V | keine 5-V-Module (TJA1050, MCP2515) |
| OBD-Stecker oder OBD-Verteiler | mit Verteiler bleibt die Buchse für die Diagnose frei |
| Step-down 12 V → 5 V | an der Bordbatterie, nicht an der Starterbatterie |

### Verdrahtung

| CAN-Modul | Nach |
|---|---|
| 3V3 | ESP 3V3 |
| GND | ESP GND **und** Fahrzeugmasse (OBD-Pin 4 oder 5) |
| CRX (RXD, R) | ESP **GPIO 4** (einstellbar) |
| **CTX (TXD, D)** | **an 3V3 des ESP**, nicht an einen GPIO. So kann das Modul auch bei einem Fehler nichts senden |
| CANH | CAN-H des Karosserie-Busses |
| CANL | CAN-L des Karosserie-Busses |

- **Abschlusswiderstand abschalten:** Viele Module haben 120 Ω zwischen CANH und CANL (Lötbrücke, Jumper oder Widerstand *R2*). Der Bus im Fahrzeug ist schon abgeschlossen, der Widerstand muss weg.
- **Nicht dauerhaft an OBD-Pin 16:** Dort liegt immer die Starterbatterie an, der Node würde sie leeren.
- Kurze Leitungen, CANH und CANL verdrillt.

### Welche Pins an der OBD-Buchse?

Das ist je nach Fahrzeug verschieden. Der Karosserie-Bus läuft mit **50 kbit/s**, der Motor-Bus mit 500 kbit/s:

| CAN-H / CAN-L | Bekannt von |
|---|---|
| Pin 6 / 14 | Citroën Jumper 2018 |
| Pin 1 / 9 | Fiat Ducato 2019 (dort über ein Fiat-Adapterkabel) |

**So findest du es heraus:** Zündung einschalten, zuerst 6 und 14 anschließen und in der Web-Oberfläche auf *Fahrzeug* schauen.

| Anzeige | Bedeutung |
|---|---|
| Verbunden, 50 kbit/s | richtig |
| Falscher Bus, 500 kbit/s | Motor-Bus: 1 und 9 probieren |
| Signal da, aber nicht lesbar | CANH und CANL vertauscht, oder Wackelkontakt |
| Kein Signal | Zündung aus, falsche Pins oder CRX am falschen GPIO |
| 50 kbit/s, aber unbekanntes Fahrzeug | richtiger Bus, aber andere Baureihe |

Weil der Node nur zuhört, stört er auch am falschen Bus nicht.

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Danach:

1. Unter *Fahrzeug* den GPIO für CAN RX prüfen (Standard 4).
2. Zündung einschalten und bis zu 10 Sekunden warten, bis *Verbunden* dasteht.
3. Kilometerstand, Tank und Außentemperatur mit dem Tacho vergleichen, dann jede Tür einmal öffnen.

Stimmt etwas nicht: Unter *Debug* die Liste herunterladen und dazuschreiben, was der Tacho zeigt.

## MQTT

Basis-Topic `camper/can`, ein Topic pro Wert. Zustände sind `1` oder `0`. Der Node nimmt keine Befehle für das Fahrzeug an. Alle Topics: **[docs/TOPICS.md](../../docs/TOPICS.md#fahrzeugdaten-campercan)**.

Am Display lassen sich die Werte als eigene Kacheln anlegen, zum Beispiel mit `camper/can/odometer`.

## Fehlersuche

- **Kilometerstand fehlt:** Er kommt nur, solange der Bus wach ist. Zündung einschalten.
- **Handbremse stimmt nicht:** Sie zählt nur bei eingeschalteter Zündung.
- **Werte verschwinden während der Fahrt:** Verstummt der Bus bei eingeschalteter Zündung, löscht der Node nach 10 Sekunden die Werte, damit kein altes Tempo stehen bleibt. Stecker und Kabel prüfen (*Einstellungen → Ereignisse*).
- **Tempo:** Es kann ein bis zwei km/h vom Tacho abweichen, der Tacho zeigt mehr an.

### Serieller Monitor (115200 Baud)

`read` (Werte anzeigen), `ids` (empfangene CAN-IDs), `noauth` (Web-Login auf Werks-Login zurücksetzen), `help`.

## Selbst bauen

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen, erstes Flashen, LittleFS-Plugin und Hilfe bei Upload-Problemen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

| Einstellung | Wert |
|---|---|
| Sketch | `firmware/can/camper_can` |
| Board | ESP32-C3 Super Mini, ESP32-S3 oder ESP32 DevKit, Einstellungen siehe docs/ARDUINO.md |
| Zusätzliche Bibliotheken | keine, der CAN-Treiber gehört zum Board-Paket |
| Pins | `CAN_RX_PIN` in `config_local.h` (Standard 4). `CAN_TX_PIN` (Standard 5) braucht der Treiber, angeschlossen wird er nicht |
| Web-Oberfläche | einmalig über das Upload-Formular (`http://<ip>/` → `data/index.html.gz`) |

## Technik

- `sensor.cpp`: CAN-Controller im Nur-Hören-Betrieb, Suche der Bitrate (50, 500, 125, 250 kbit/s), Zustand des Busses
- `can_x290.*`: Dekoder ohne Arduino, eine Funktion je CAN-ID
- `tests/run.sh`: Test des Dekoders am PC, läuft auch in der GitHub Action

Ein anderes Fahrzeug braucht einen eigenen Dekoder neben `can_x290.*`.

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md).

Die Bedeutung der CAN-Daten stammt aus [x290-body-can](https://github.com/rene-o/x290-body-can) von rene-o (Signalliste CC BY 4.0), dazu Ölwechsel und Service von [schleeh.de](https://schleeh.de/2026/12/31/kilometerstand-fiat-ducato-home-assistant-wican/). Der Code ist selbst geschrieben.

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
