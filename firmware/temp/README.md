# Temp-Node – bis zu 8 Temperaturfühler mit Alarm-Grenzwerten

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr).

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32-C3 Super Mini oder ESP8266 (NodeMCU, Wemos D1 mini) + DS18B20 |
| **Status** | stabil |
| **Basis-Topic** | `camper/temp` |
| **Setup-WLAN** | `Temp-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/temp.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Liest bis zu **8 DS18B20-Temperaturfühler** an einem 1-Wire-Bus – z. B. Kühlschrank, Gefrierfach, Innenraum und außen – und meldet, wenn ein Wert zu lange zu hoch oder zu niedrig ist. Teil des Verbunds [VanNode](../../README.md); was alle Geräte gemeinsam haben (Update, Sicherung, Login …), steht in [Betrieb](../../docs/betrieb.md).

## Funktionen

- Fühler werden am Bus **automatisch gefunden** und in der Web-Oberfläche benannt, keine Adressen im Code
- **Alarm-Grenzwerte** je Fühler mit Verzögerung (z. B. „Kühlschrank über 8 °C seit 15 min“), per MQTT auch ohne Home Assistant nutzbar; das [Display](../display/README.md) zeigt sie als Warnung
- Live-Werte, Min/Max seit Start, Offset-Korrektur je Fühler
- Werte per MQTT mit Home-Assistant-Discovery
- 1-Wire-Pin in der Web-Oberfläche wählbar

## Hardware

| | ESP8266 (NodeMCU / D1 mini) | ESP32-C3 |
| --- | --- | --- |
| DS18B20 DATA | **GPIO4** (D2) | GPIO4 |
| DS18B20 VDD | 3,3 V | 3,3 V |
| DS18B20 GND | GND | GND |

Zwischen DATA und 3,3 V gehört **ein 4,7-kΩ-Pull-up** (einmal pro Bus, nicht pro Fühler). Alle Fühler hängen parallel an denselben drei Leitungen. Bei langen Leitungen (> 5 m) oder vielen Fühlern ggf. 2,2 kΩ verwenden. Beim ESP8266 GPIO0, GPIO2 und GPIO15 meiden (Boot-Pins). Anderer Pin: *Einstellungen → Messung → 1-Wire-Pin* (das Gerät startet danach neu).

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Danach:

1. Reiter **Sensoren**: Unter „Gefunden am 1-Wire-Bus“ jeden Fühler mit **+ Übernehmen** hinzufügen, Name und ID vergeben, **Sensoren speichern**.
2. Welcher Fühler welcher ist: einen in der Hand anwärmen und zusehen, welcher Wert steigt.
3. Optional Alarm-Grenzwerte setzen (siehe unten).

## Bedienung

| Live | Sensoren |
| --- | --- |
| ![](images/tab-live.png) | ![](images/tab-sensors.png) |

| MQTT | WiFi |
| --- | --- |
| ![](images/tab-mqtt.png) | ![](images/tab-wifi.png) |

Die Bilder zeigen Beispieldaten.

### Alarm-Grenzwerte

Im Reiter **Sensoren** hat jeder Fühler drei Felder:

| Feld | Bedeutung |
| --- | --- |
| Alarm unter °C | Alarm, wenn der Wert darunter liegt (leer = aus) |
| Alarm über °C | Alarm, wenn der Wert darüber liegt (leer = aus) |
| Verzögerung min | So lange muss die Grenze ununterbrochen verletzt sein (0–240, 0 = sofort) |

Beispiele: Kühlschrank „über 8 °C, 15 min“ (Türöffnen löst nichts aus), Gefrierfach „über −12 °C, 30 min“, Innenraum „unter 5 °C, 0 min“ als Frostwarnung.

Der Alarm geht weg, sobald der Wert 0,5 °C zurück im erlaubten Bereich ist, ohne Verzögerung. So flackert er nicht, wenn der Wert genau an der Grenze liegt. Liefert ein Fühler keine Messung mehr, bleibt sein Alarmzustand stehen; der Ausfall selbst ist über `<id>/available` sichtbar. Nach dem Speichern der Sensorliste beginnt die Verzögerung neu.

Auf der Live-Seite haben Kacheln im Alarm einen roten Rahmen, darüber steht der Alarmtext.

## MQTT

Basis-Topic `camper/temp` (in der Web-Oberfläche änderbar): je Fühler `…/<id>` in °C, Alarme unter `…/<id>/alarm`, `…/alarm` und `…/alarm_text`, alle Fühler als JSON in `…/sensors`. Alle Topics und Befehle: [docs/TOPICS.md](../../docs/TOPICS.md#temperaturen-campertemp).

Gesendet wird nach jeder Messung (Intervall in der Web-Oberfläche, Standard 10 s), spätestens jede Minute. Liefert ein Fühler keinen gültigen Wert (abgezogen, Kabelbruch, 85-°C-Startwert), wird kein Wert gesendet und die Entität in Home Assistant als nicht verfügbar markiert.

In Home Assistant erscheint **ein** Gerät „Temp Node“ mit einer Temperatur-Entität pro Fühler, einem Alarm-Binärsensor pro Fühler mit Grenzwerten, dem Gesamtalarm „Temperatur-Alarm“ und dem Alarmtext. Die `unique_id` basiert auf der Fühleradresse: Umbenennen oder eine neue ID behält die Historie. Wird ein Fühler entfernt, verschwindet auch seine Entität.

**Umstieg von ESPHome:** Das alte ESPHome-Gerät in Home Assistant unter *Einstellungen → Geräte & Dienste → ESPHome* löschen. Die Adressen aus dem ESPHome-Log tauchen in der Web-Oberfläche unter „Gefunden am 1-Wire-Bus“ wieder auf (ESPHome schreibt sie in umgekehrter Byte-Reihenfolge: `0x0b000000671daa28` entspricht `28AA1D670000000B`).

## Fehlersuche

| Problem | Lösung |
| --- | --- |
| Fühler wird nicht gefunden | Pull-up 4,7 kΩ zwischen DATA und 3,3 V prüfen; im seriellen Monitor `scan`, dann `bus` |
| Wert springt auf 85 °C oder fehlt | Startwert bzw. Kabelbruch, wird nicht gesendet; Verkabelung und Pull-up prüfen, bei langen Leitungen 2,2 kΩ |
| Login vergessen | im seriellen Monitor `noauth` ([Einrichten](../../docs/einrichten.md#login-vergessen)) |

Serieller Monitor (115200 Baud): `read` (Werte), `scan` (Bus neu durchsuchen), `bus` (gefundene Adressen), `noauth`, `help`.

## Selbst bauen

Allgemein: [Selbst bauen](../../docs/ARDUINO.md). Für dieses Gerät:

| Einstellung | Wert |
| --- | --- |
| Sketch | `camper_temp/camper_temp.ino` |
| Board | ESP32-C3 Super Mini oder ESP8266 (NodeMCU / D1 mini, Flash Size **4MB (FS:1MB OTA:~1019KB)**) |
| Zusätzliche Bibliotheken | OneWire 2.3.8, DallasTemperature 4.0.6; auf ESP8266 ESP Async TCP 2.0.0 statt Async TCP |
| Web-Oberfläche | als LittleFS-Image; **überschreibt die gespeicherten Einstellungen** (`config.json`). Später nur noch `data/index.html.gz` über die Web-Oberfläche hochladen |

## Technik

| Datei | Inhalt |
| --- | --- |
| `config.h` | Pin, Standardwerte, Anzahl Fühler |
| `temp_sensor.cpp` | 1-Wire-Busscan, nicht blockierende Messung, Plausibilitätsprüfung, Min/Max |
| `mqtt_ha.cpp` | MQTT, Home-Assistant-Discovery, Aufräumen gelöschter/umbenannter Fühler |
| `webserver.cpp` | Web-Oberfläche (gzip), REST-API, Einstellungen in LittleFS |
| `wifi_manager.cpp` | WLAN mit Setup-WLAN (ESP8266 und ESP32) |

Quelle der Web-Oberfläche ist `camper_temp/web/index.html`, auf das Gerät kommt `camper_temp/data/index.html.gz`.

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
