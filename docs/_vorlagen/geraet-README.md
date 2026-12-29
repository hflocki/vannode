# Example-Node – kurz, was das Gerät tut

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr).

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32-C3 Super Mini + Sensor |
| **Status** | experimentell |
| **Basis-Topic** | `camper/example` |
| **Setup-WLAN** | `Example-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/example.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Ein Absatz: Wofür ist das Gerät da, was misst oder steuert es im Camper? Teil des Verbunds [VanNode](../../README.md); was alle Geräte gemeinsam haben (Update, Sicherung, Login …), steht in [Betrieb](../../docs/betrieb.md).

## Funktionen

- Was es kann, ein Punkt je Funktion

## Hardware

### Teile

| Teil | Hinweis |
| --- | --- |
| ESP32-C3 Super Mini | |

### Verdrahtung

| Sensor | ESP |
| --- | --- |
| DATA | GPIO4 |

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Hier nur, was für dieses Gerät dazukommt.

1. …

## Bedienung

Die Web-Oberfläche (*Reiter*, Karten) und gerätetypische Themen, je Thema ein `###`.

## MQTT

Basis-Topic `camper/example`. Besonderheiten (z. B. Befehle, Home-Assistant-Entitäten). Alle Topics: [docs/TOPICS.md](../../docs/TOPICS.md).

## Fehlersuche

| Problem | Lösung |
| --- | --- |
| … | … |

## Selbst bauen

Sketch `example/example.ino`, Board und Einstellungen wie in [docs/ARDUINO.md](../../docs/ARDUINO.md). Besonderheiten dieses Geräts: …

## Technik

Aufbau des Codes, Protokoll, Tests (optional).

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](../../LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
