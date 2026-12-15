# Level-Node – Neigung und Keilhöhe für jedes Rad

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr).

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32 (S3, C3 oder klassisch) + BNO085 oder MPU-6050 |
| **Status** | stabil |
| **Basis-Topic** | `camper/level` |
| **Setup-WLAN** | `Level-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/level.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Firmware für einen ESP32 (ESP32-S3, ESP32-C3 oder klassischer ESP32) mit einem **Adafruit BNO085** oder einem günstigen **MPU-6050**, die Längs- und Querneigung des Wohnmobils misst und für **jedes der vier Räder** anzeigt, wie hoch der Keil sein muss, damit das Fahrzeug waagerecht steht.

> **Ursprung:** Dieses Projekt basiert auf dem [ESP32 Adafruit BNO085 Caravan-Levelsensor](https://github.com/klehnst/ESP32-Adrafruit-BNO085-HomeAssistant-Caravan-Levelsensor-MQTT) von **klehnst** – vielen Dank für die Vorarbeit (BNO085-Anbindung, Einbaulagen, Wasserwaagen-Oberfläche, HA-Kachel, 3D-Druck-Gehäuse). Wer einen **Wohnwagen** mit Stützrad nivellieren will, ist dort richtig: Der Wohnwagen-Modus ist hier bewusst entfernt.

## Funktionen

- Werte per **MQTT** mit Home-Assistant-Discovery, Topics `camper/level/…` wie bei den anderen Geräten in diesem Repo
- Web-Oberfläche mit Wasserwaage, Draufsicht mit den vier Keilhöhen, Tara, Fahrzeugmaßen, MQTT- und WLAN-Einstellungen
- Wird direkt auf dem [Wandpanel](../display) und der [Pocket-Node](../pocket) angezeigt, dazu eine Kachel für Home Assistant (`ha-card/`)

## Hardware

- ESP32-S3, ESP32-C3 Super Mini oder ESP32 DevKit
- [Adafruit BNO085](https://www.adafruit.com/product/4754) (I2C, Adresse 0x4A) – Empfehlung
- oder ein **MPU-6050**-Modul (z. B. GY-521, I2C, Adresse 0x68 oder 0x69) als günstige Alternative

Welcher Sensor dran ist, erkennt der Node beim Start selbst (zuerst BNO085, dann MPU-6050); die Webseite zeigt ihn unter *Einstellungen → Sensor*. Der BNO085 rechnet Beschleunigung und Kreisel selbst zusammen und ist ab Werk kalibriert. Beim MPU-6050 nutzt der Node nur die Schwerkraft (Beschleunigungssensor mit Tiefpass), das reicht im Stand. Einzelne Module haben aber einen Nullpunktfehler von bis zu etwa 1–2°: nach dem Einbau einmal auf ebenem Boden **Tara** setzen.
- 3D-Druck-Gehäuse aus dem Original-Projekt unter [`3d-print/`](3d-print)

| BNO085 / MPU-6050 | ESP32 |
|---|---|
| VIN | 3V3 |
| GND | GND |
| SDA | `PIN_I2C_SDA` (Standard GPIO2, ESP32-C3: GPIO4) |
| SCL | `PIN_I2C_SCL` (Standard GPIO1, ESP32-C3: GPIO10) |

Die Standard-Pins gelten für die fertigen `.bin` aus den Releases (`level-node-esp32s3` bzw. `level-node-esp32c3`). Andere Pins (z. B. SDA GPIO1 / SCL GPIO2) stellst du auf der Webseite unter *Einstellungen → Sensor* ein, das Gerät startet danach neu. `PIN_I2C_SDA` / `PIN_I2C_SCL` in `config_local.h` ändern nur den Standard.

Beim MPU-6050 bleiben `XDA`, `XCL` und `INT` frei, `AD0` offen (Adresse 0x68) oder an 3V3 (0x69).

Den Sensor fest mit dem Fahrzeug verbinden. Die Einbaulage (flach oder an einer Wand, USB-Anschluss zeigt nach …) stellt man in der Web-Oberfläche ein.

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Für dieses Gerät:

1. Reiter **Fahrzeug**: Spurweite, Radstand und Einbaulage eintragen. Prüfen: Fahrzeug vorne anheben → Längsneigung wird positiv; links anheben → Querneigung wird positiv. Stimmt eine Richtung nicht, andere Einbaulage wählen. Beim MPU-6050 sind die Achsen auf dem Modul anders aufgedruckt als beim BNO085 – die passende Einbaulage also immer so ausprobieren.
2. Reiter **Tara**: Fahrzeug auf einem sicher ebenen Platz mit einer Wasserwaage ausrichten, **Tara setzen**.

## Bedienung

| Live | Fahrzeug | Tara |
|---|---|---|
| ![](docs/web-live.png) | ![](docs/web-vehicle.png) | ![](docs/web-tare.png) |

### Keile ablesen

Die Live-Seite zeigt für jedes Rad die nötige Keilhöhe. Das höchste Rad bekommt 0 cm, alle anderen werden auf seine Höhe gebracht. Die Werte gelten für die gerade gemessene Neigung: nach dem Auffahren auf die Keile ändern sie sich, bis „Waagerecht“ erscheint. Zum Einweisen auf dem Handy **Schnell senden** einschalten (5 Hz statt alle 2 s).

Die Wasserwaage zeigt wie eine echte Libelle: Die Blase wandert zur **hohen** Seite.

## MQTT

Basis-Topic `camper/level` (in der Web-UI änderbar): Neigung `…/pitch`, `…/roll`, Keilhöhen `…/wedge_fl` …, Befehle wie Tara unter `…/cmd/…`. Alle Topics und Befehle: **[docs/TOPICS.md](../../docs/TOPICS.md#levelsensor-camperlevel)**.

In Home Assistant erscheint ein Gerät „Level Node“. Beim ersten Verbinden löscht die Firmware die Einträge der Original-Firmware (`wowa_level`), damit kein zweites, totes Gerät stehen bleibt.

### Home-Assistant-Kachel

`ha-card/camper-level-card.js` zeigt Längs- und Querneigung mit kippenden Fahrzeugbildern, die vier Keile und optional einen Schnell-Modus-Knopf.

1. `camper-level-card.js` nach `/config/www/camper-level-card/` kopieren, die Bilder aus `ha-card/img/` nach `/config/www/camper-level-card/img/`.
2. *Einstellungen → Dashboards → ⋮ → Ressourcen*: `/local/camper-level-card/camper-level-card.js` als JavaScript-Modul hinzufügen.
3. Karte „Camper Ausrichtung“ hinzufügen und die Entitäten wählen: Längs- und Querneigung, die vier Keile, „Waagerecht“ als Level-Status, „MQTT schnell (5 Hz)“ als Boost-Schalter.

Bestehende Dashboards mit `custom:wowa-level-card` funktionieren weiter.

## Fehlersuche

### Serieller Monitor

115200 Baud. Befehle: `read` (Neigung und Keile), `tare`, `notare`, `sensor` (Sensor neu starten), `noauth` (Web-Login auf Werks-Login zurücksetzen), `help`.

## Selbst bauen

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen, erstes Flashen, LittleFS-Plugin und Hilfe bei Upload-Problemen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

| Einstellung | Wert |
|---|---|
| Board | ESP32-S3 (Release-Datei `level-node-esp32s3`) oder ESP32-C3 Super Mini (`level-node-esp32c3`), ESP32 DevKit geht auch |
| Zusätzliche Bibliothek | SparkFun BNO08x Cortex Based IMU 1.0.6 (auch nötig, wenn nur ein MPU-6050 dran ist; der MPU-6050 braucht keine eigene Bibliothek) |
| Sketch | `camper_level/camper_level.ino` |
| Web-Oberfläche | als LittleFS-Image aus `data/` (Plugin siehe docs/ARDUINO.md). Danach startet das Gerät mit leeren Einstellungen bzw. den Werten aus `config_local.h` |

## Technik

### Was gegenüber dem Original anders ist

**Umbau auf Camper**
- Nur noch Wohnmobil mit vier Keilen; Wohnwagen-Modus (Stützrad, Achse–Stützrad, Keil links/rechts) entfernt
- Alles von `wowa` auf `camper` umbenannt: Sketch `camper_level.ino`, Topics `camper/level`, HA-Gerät „Camper Level“, Access Point `Camper-Level-XXXXXX`, Hostname `camper-level`
- Gleicher Aufbau wie die anderen Geräte: Web-Oberfläche im gemeinsamen Stil, Web-Login (ab Werk `admin` / `admin`), Last Will mit QoS 1, `config_local.h` für eigene Passwörter und Standardwerte, Reiter WiFi mit Sendeleistung und „AP nur als Notfall“

**Fehler behoben**
- **Keilhöhen waren nur halb so groß wie nötig.** Das Original hat die tiefen Räder nur auf die Höhe der Fahrzeugmitte angehoben. Da sich die hohe Seite nicht absenken lässt, muss jedes Rad auf das **höchste** Rad gebracht werden. Steht der Camper z. B. nur seitlich schief, braucht die tiefe Seite den vollen Höhenunterschied über die Spurweite, nicht den halben.
- **Die Konfiguration samt WLAN- und MQTT-Passwort war über `http://<ip>/config.json` für jeden im Netz abrufbar**, weil das ganze Dateisystem ausgeliefert wurde. Jetzt wird nur noch die Web-Oberfläche ausgeliefert.
- `/api/config` hat alle Passwörter im Klartext an den Browser geschickt – jetzt nie mehr.
- Der Glättungsfilter ließ sich schalten, wurde aber nirgends angewendet. Jetzt glättet er wirklich (gleitender Mittelwert).
- Die „Temperatur“ war ein Zufallswert aus einem unbeschalteten Analog-Pin – entfernt.
- Fehlte die Spurweite in der gespeicherten Konfiguration, wurde sie 0 und alle Keile auch.
- Neustart und Flash-Schreiben passieren nicht mehr im Web-Task (konnte den ESP aufhängen).
- Der BNO085 wird erneut gesucht, wenn er beim Start nicht gefunden wurde, statt bis zum nächsten Neustart auszufallen.
- Doppelte HA-Entitäten (Toleranz, Filter und MQTT-Tempo jeweils zweimal) zusammengefasst; Einstellungen werden nur bei Änderung und einmal pro Minute gesendet statt fünfmal pro Sekunde.
- „MQTT schnell“ (5 Hz) schaltet sich nach 10 Minuten selbst wieder ab.

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md). Das Original von [klehnst](https://github.com/klehnst/ESP32-Adrafruit-BNO085-HomeAssistant-Caravan-Levelsensor-MQTT) steht unter der MIT-Lizenz (Copyright (c) 2026 klehnst, siehe [LICENSE-klehnst-MIT](LICENSE-klehnst-MIT)); seine übernommenen Teile (Sensor-Grundlogik, Einbaulagen, HA-Kachel, Bilder, 3D-Druck-Dateien) bleiben auch unter dieser Lizenz nutzbar.

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
