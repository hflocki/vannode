# Example-Node – TODO: kurz, was das Gerät tut

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr).

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32-C3 Super Mini |
| **Status** | experimentell |
| **Basis-Topic** | `camper/example` |
| **Setup-WLAN** | `Example-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | – |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

> TODO: Ein Satz, was das Gerät misst oder steuert.

ESP32-Firmware für das Wohnmobil im Verbund [VanNode](../../README.md): Werte per **MQTT** mit Home-Assistant-Discovery, eigene **Web-Oberfläche** zum Einrichten, Updates ohne USB.

## Funktionen

- Werte per MQTT unter `camper/example/<key>`, Home Assistant legt die Entitäten automatisch an
- Web-Oberfläche: Live-Werte, Einstellungen, MQTT, WLAN, Login (ab Werk `admin` / `admin`)
- Setup-WLAN `Example-Node-XXXXXX` (192.168.4.1) beim ersten Start und wenn das WLAN 60 s fehlt
- Firmware (`.bin`) und Web-Oberfläche (`index.html.gz`) im Web-UI hochladbar, dazu Arduino-OTA
- TODO: gerätespezifische Funktionen

## Hardware

| Teil | Hinweis |
|---|---|
| ESP32-C3 Super Mini oder ESP32-S3 | |
| TODO: Sensor | Anschluss an GPIO `SENSOR_PIN` (`config.h`) |

TODO: Anschlussplan / Foto.

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). TODO: Was bei diesem Gerät dazukommt (Sensoren zuordnen, Pins …).

## MQTT

Basis-Topic `camper/example`: ein Topic pro Wert (`VALUES[]` in `sensor.cpp`), dazu `status`, `info`, `rssi` und `…/cmd/measure`. Alle Topics: **[docs/TOPICS.md](../../docs/TOPICS.md#muster-gerät-camperexample)**.

TODO: eigene Werte und Befehle in `docs/TOPICS.md` unter einem eigenen Abschnitt eintragen und hier nur das Basis-Topic nennen.

## Fehlersuche

### Serieller Monitor (115200 Baud)

`read` (Werte anzeigen), `measure` (sofort messen), `noauth` (Web-Login auf Werks-Login zurücksetzen), `help`.

## Selbst bauen

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen, erstes Flashen, LittleFS-Plugin und Hilfe bei Upload-Problemen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

| Einstellung | Wert |
|---|---|
| Board | ESP32-C3 Super Mini (bzw. ESP32-S3), Einstellungen siehe docs/ARDUINO.md |
| Zusätzliche Bibliotheken | TODO: Sensor-Bibliothek (auch in `docs/ARDUINO.md` und `build.yml` eintragen) |
| Web-Oberfläche | einmalig über das Upload-Formular (`http://<ip>/` → `data/index.html.gz`) |

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
