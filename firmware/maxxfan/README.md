# MaxxFan-Node – Dachlüfter über das VanTurtle-Board

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr). Der Lüfter wird aus der Ferne geschaltet – vorher sicherstellen, dass niemand gefährdet wird.

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32-C3 + VanTurtle-Board |
| **Status** | stabil |
| **Basis-Topic** | `camper/maxxfan` |
| **Setup-WLAN** | `MaxxFan-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/maxxfan.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Firmware für einen **ESP32-C3** mit dem **VanTurtle**-Board (TCA9555-Port-Expander), die eine MaxxFan-Dachhaube per **MQTT** steuert – reines **Arduino**, ohne ESPHome. Aufbau wie [tanklevel-node](../tanklevel) und [heater-node](../heater):

## Funktionen

- Tastendrücke der MaxxFan-Bedienung (Auto, Richtung, Ein/Aus, Schneller, Langsamer, Piep) für **Port 0 (RJ11)** und **Port 1 (RJ45)**
- Eingang **Auto Hold** und **Controller-LED** je Port
- **Stufe setzen** (0–10): 1–10 wie früher: 10× Langsamer bis zur kleinsten Stufe, dann (Stufe−1)× Schneller. **Stufe 0 = Haube zu** (wie „Schließen“)
- **Schließen:** 11× Langsamer, schließt die Haube aus jeder Stufe. „Ein/Aus“ öffnet die Haube nur
- **Sync auf AUS** (Auto drücken → auf Auto Hold warten → Ein/Aus), wie das bisherige ESPHome-Script
- Home-Assistant-Auto-Discovery, Web-Oberfläche mit Bedienung, Einstellungen und Firmware-Update

## Hardware

Der ESP32-C3 sitzt zusammen mit dem VanTurtle-Board direkt im Lüftergehäuse und wird aus der Lüfterversorgung (9–14 V) gespeist. Laut VanTurtle eine Sicherung zwischen VCC und Batterie vorsehen; das Board wird etwas warm, also nicht dicht einpacken. Wird ein 5-V-Wandler für den ESP genutzt, muss er 14 V Eingang abkönnen.

| Signal | ESP32-C3 | `config.h` |
| --- | --- | --- |
| I2C SDA | GPIO5 | `I2C_SDA_PIN` |
| I2C SCL | GPIO6 | `I2C_SCL_PIN` |
| TCA9555 | Adresse 0x27 | `TCA9555_ADDR` |

Belegung des TCA9555 (wie in der VanTurtle-Vorlage), je Port `n` = 0 oder 1, Pin = `n*8 + x`:

| x | Funktion | Richtung |
| --- | --- | --- |
| 0 | Auto Hold | Eingang |
| 1 | Controller-LED | Ausgang |
| 2 | Auto | Taste |
| 3 | Richtung | Taste |
| 4 | Ein/Aus | Taste |
| 5 | Schneller | Taste |
| 6 | Langsamer | Taste |
| 7 | Piep | Taste |

Tasten werden als Impuls ausgegeben (Standard 150 ms, im Web-UI einstellbar), mit gleich langer Pause bis zum nächsten Druck am selben Port. Ausgänge sind wie bei ESPHome aktiv HIGH (`OUTPUT_ACTIVE_HIGH`), der Auto-Hold-Eingang aktiv HIGH (`HOLD_ACTIVE_HIGH`).

### Haubenkontakt (optional)

Die MaxxFan meldet nicht, ob die Haube offen ist. Ein Reedkontakt (Fenster-/Türkontakt mit Kabel) liefert diese Rückmeldung: Kontakt an den Rahmen, Magnet an die Haube, am besten auf der Seite, die beim Öffnen zuerst abhebt. Die zwei Adern kommen zwischen einen freien GPIO des ESP32-C3 und GND, einen Widerstand braucht es nicht (interner Pull-up).

| Einstellung | Wert |
| --- | --- |
| Reedkontakt an | Web-UI *MaxxFan → Haubenkontakt*: GPIO 0, 1, 3, 4, 7, 10, 20 oder 21, Standard „nicht verbaut“ (`DEFAULT_LID_PIN` = -1) |
| Umkehren | aus = Schließer (Magnet am Kontakt = Haube zu, Pin LOW); an = Öffner |

Ohne Kontakt ändert sich nichts. Mit Kontakt meldet der Node `…/lid` = `open`/`closed`, zeigt den Zustand im Reiter *Live* und legt in Home Assistant einen Fenster-Sensor „Lid“ an. Bleibt die Haube 90 s nach „Schließen“ (oder Stufe 0) offen, steht das im Ereignis-Log.

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Für dieses Gerät:

1. **Einstellungen**: aktive Ports wählen (optional feste IP) → Speichern & Neustart.
2. Ab Werk ist nur **Port 1 (RJ45)** aktiv. Wer RJ11 nutzt, schaltet Port 0 ein.

Ist das WLAN länger als eine Minute weg, öffnet sich der Setup-AP wieder; der ESP versucht parallel weiter, sich zu verbinden.

## Bedienung

Gleicher Aufbau und gleiche Optik wie bei tanklevel-node, temp-node und heater-node: Kopfzeile mit Statuspunkten (Board, WLAN, MQTT), Reiter mit Symbolen.

- **Live:** Ein/Öffnen, Schließen, Auto, Richtung, Langsamer, Schneller, Stufe 1–10 setzen, Auto-Hold-Anzeige, Sync auf AUS, Haube offen/zu (mit Haubenkontakt)
- **MaxxFan:** Bedienteil je Port (Controller-LED, Piep als Verbindungstest), Ports ein/aus, Tastendruck-Dauer, Sync-Port, Haubenkontakt
- **Verbindung:** Verbindungsstatus, WLAN, feste IP, MQTT-Broker, Basis-Topic, Home-Assistant-Discovery, Access Point
- **Einstellungen:** Status, Web-Login (immer an, ab Werk `admin` / `admin`; vergessen: mit Erase All Flash neu flashen), Firmware- & Web-Update, Sicherung, Ereignisse, Neustart, Werkseinstellungen

Zum Ausprobieren ohne Gerät: [`docs/mockups/maxxfan.html`](../../docs/mockups/maxxfan.html) im Repo-Hauptordner (siehe [Mockups](../../docs/entwickeln.md#web-oberflächen-und-mockups)).

## MQTT

Basis-Topic `camper/maxxfan` (in der Web-UI änderbar). Je Anschluss `p<n>` gibt es Tasten-Befehle (`…/cmd/p1/faster` …), die Stufe (`…/cmd/p1/speed/set`) und „Haube schließen“. Alle Topics und Befehle: **[docs/TOPICS.md](../../docs/TOPICS.md#dachlüfter-campermaxxfan)**.

Beispiel:

```
mosquitto_pub -h <broker> -t camper/maxxfan/cmd/p1/faster -m PRESS
mosquitto_sub -h <broker> -t 'camper/maxxfan/#' -v
```

### Home Assistant

Mit Discovery erscheint ein Gerät **„MaxxFan Node“** mit Tasten-Entitäten je aktivem Port (Piep und LED unter *Konfiguration*), Stufen-Regler (0–10, 0 = zu), Taste „Close Lid“, LED-Schalter, Auto-Hold-Sensor, Fenster-Sensor „Lid“ (nur mit Haubenkontakt), „Sync to OFF“, Neustart und Diagnose (WLAN, Port-Expander). Deaktivierte Ports werden aus HA entfernt.

**Umstieg von ESPHome:** Das alte ESPHome-Gerät in HA unter *Einstellungen → Geräte & Dienste → ESPHome* löschen. Die Entity-IDs ändern sich, Automationen und Dashboards (z. B. Display-Panels) müssen auf die neuen Entitäten oder direkt auf die MQTT-Topics umgestellt werden.

**Hinweis:** Die MaxxFan meldet ihren Zustand (an/aus, Stufe) nicht zurück – wie bei ESPHome werden nur Tastendrücke gesendet. „Sync auf AUS“ bringt sie in einen bekannten Zustand. Ob die Haube offen ist, liefert nur der optionale [Haubenkontakt](#haubenkontakt-optional).

## Selbst bauen

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen, erstes Flashen, LittleFS-Plugin und Hilfe bei Upload-Problemen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

| Einstellung | Wert |
| --- | --- |
| Board | ESP32-C3 (VanTurtle-Board), Flash Size 4MB |
| Zusätzliche Bibliotheken | keine |
| Sketch | `camper_maxxfan/camper_maxxfan.ino` |
| Web-Oberfläche | als LittleFS-Image (Plugin siehe docs/ARDUINO.md). Die Einstellungen liegen im NVS, ein LittleFS-Upload löscht sie nicht |

Vor dem ersten Flashen in `config_local.h` `DEFAULT_AP_PASSWORD` und `DEFAULT_OTA_PASSWORD` setzen. Ohne LittleFS-Image zeigt das Gerät eine Notseite mit Hinweis und Firmware-Update.

**Updates ohne USB** (das Gerät sitzt im Lüftergehäuse): im Web-UI unter **Einstellungen → Firmware- & Web-Update**. Welche Datei gemeint ist, erkennt die Firmware am Namen:

| Datei | Wirkung |
| --- | --- |
| `….ino.bin` (*Sketch → Kompilierte Binärdatei exportieren*) | neue Firmware, danach Neustart |
| `data/index.html.gz` | nur die Web-Oberfläche wird ersetzt, ohne Neustart |
| LittleFS-Image (Dateiname enthält `littlefs` oder `spiffs`) | ganzes Dateisystem, danach Neustart |

Alternativ per Arduino-OTA (`maxxfan-node` unter Netzwerk-Ports); auch ein Dateisystem-Upload über `espota -s` wird angenommen.

## Technik

```
camper_maxxfan/        Sketch für die Arduino IDE
camper_maxxfan/web/    Quelle der Web-Oberfläche (index.html)
camper_maxxfan/data/   LittleFS-Inhalt: index.html.gz (komprimiert, wird hochgeladen)
```

| Datei | Inhalt |
| --- | --- |
| `config.h` | Pins, I2C-Adresse, Polarität, Standardwerte, `FW_VERSION` |
| `tca9555.*` | Treiber für den Port-Expander (keine Library nötig) |
| `fan_control.*` | Tastendrücke (nicht blockierend), Auto-Hold-Eingang, LED, Sync-Ablauf |
| `lid.*` | optionaler Reedkontakt an der Haube (entprellt, Warnung, wenn sie nach „Schließen“ offen bleibt) |
| `mqtt_ha.*` | MQTT, Home-Assistant-Discovery |
| `webserver.*` | Web-Oberfläche aus LittleFS, REST-API, Firmware-Update |
| `wifi_manager.*` | WLAN, feste IP, Setup-AP |
| `fwcheck.*`, `evlog.*` | Prüfung beim Firmware-Upload, Ereignis-Log (Kopien aus `firmware/_common`) |
| `safeguard.*` | Rückfall nach Update, WLAN-Änderung mit Rückweg (Kopie aus `firmware/_common`) |
| `settings.*` | Einstellungen im NVS |

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
