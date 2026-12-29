# Tanklevel-Node – Frischwasser, Grauwasser und Gas

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr). Die Gasanzeige ersetzt keinen Gaswarner und keine Sichtprüfung von Flasche und Anlage.

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32-C3 Super Mini (oder klassischer ESP32) |
| **Status** | stabil |
| **Basis-Topic** | `camper/tanklevel` |
| **Setup-WLAN** | `Tanklevel-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/tanklevel.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Misst mit **einem** ESP32-C3 (oder klassischen ESP32) Frischwasser, Grauwasser und den Füllstand der Gasflasche. Die Firmware fasst die früheren Projekte camper-waterlevel und camper-gaslevel zusammen.

Alle Werte gehen per **MQTT** (mit Home-Assistant-Discovery) raus und sind in einer gemeinsamen **Web-Oberfläche** zu sehen und einzustellen. Jeder Sensor lässt sich einzeln ein- und ausschalten.

## Funktionen

- **Frischwasser** aus [camper-waterlevel](https://github.com/hflocki/camper-waterlevel): Votronic-Tankgeber am analogen Eingang, Volt-zu-Füllstand-Matrix, Glättungsfilter
- **Grauwasser** (optional): zweiter Votronic-Geber, wahlweise Tankelektrode (wie Frischwasser) oder kapazitiver Tank-Sensor FL, mit eigener Tankgröße, Matrix und Filter
- **SuperSense** statt Votronic (optional, je Tank): SuperSense-Tanksensoren über ihre Empfängerbox (Bluetooth, bis 4 Sensoren), ohne Kabel am Tank (siehe [unten](#supersense-statt-votronic))
- **Simarine STR1/STR2/STR3** (optional, alle drei Tanks): Radar-Tanksensor über Bluetooth, ohne Kabel zum Node und ohne Einlernen am Node (siehe [unten](#simarine-str-über-bluetooth))
- **Gas** aus [camper-gaslevel](https://github.com/hflocki/camper-gaslevel): BLE-Gassensor (Standard: Rotarex DIMES / SRG WAVE), passiv über Bluetooth-Advertising, Füllstopp-Berechnung. Alternativ **Mopeka Pro** (Pro Check, Pro Check Universal, Pro Plus …) oder **Mopeka Standard** (Std Check), umschaltbar im Tab Gas

## Hardware

- ESP32-C3 Super Mini (Standard), ESP32-S3 oder klassischer ESP32 – die Pins werden je nach Chip automatisch gewählt

| Sensor | ESP32-C3 | ESP32-S3 | Klassischer ESP32 | `config.h` |
| --- | --- | --- | --- | --- |
| Frischwasser (Votronic-Tankgeber) | **GPIO0** | **GPIO1** | GPIO34 | `ADC_PIN` |
| Grauwasser (Votronic-Tankgeber, optional) | **GPIO1** | **GPIO2** | GPIO35 | `GREY_ADC_PIN` |
| Schwarzwasser (dritter Tankgeber, optional, z. B. Radar) | **GPIO3** | **GPIO3** | GPIO32 | `BLACK_ADC_PIN` |
| Gas (BLE) | keine Verkabelung, eingebautes Bluetooth | | | |

Alle Tankeingänge müssen ADC1-Pins sein (ADC2 funktioniert nicht, solange WLAN aktiv ist). GPIO2 beim C3 nicht verwenden, das ist ein Boot-Pin. Beim S3 ist GPIO0 ein Boot-Pin ohne ADC, deshalb dort GPIO1/GPIO2. Verkabelung der Tankgeber wie im [camper-waterlevel](https://github.com/hflocki/camper-waterlevel#verkabelung) beschrieben, der Grauwasser-Geber bekommt eine eigene, gleich aufgebaute Messschaltung.

**Grauwasser-Geber** – im Reiter **Tanks → Grau** unter „Gebertyp“ wählbar (Werkseinstellung in `config.h`: `GREY_SENSOR_TYPE`):

| Gebertyp | Kalibrierung |
| --- | --- |
| Votronic Tankelektrode (wie Frischwasser) | Matrix mit mehreren Punkten, Startwerte wie beim Frischwasser |
| Votronic Tank-Sensor FL (kapazitiv) | Lineares Signal: bei leerem Tank „Leer übernehmen“, bei vollem Tank „Voll übernehmen“ |

| Radar 0–5 V (z. B. Simarine STR1, alle drei Tanks) | Lineares Signal wie beim FL: „Leer übernehmen“ / „Voll übernehmen“ |

**Radar-Tankgeber (Simarine STR1, analoge Version):** geht ohne Kabel zum Node auch [über Bluetooth](#simarine-str-über-bluetooth). Er wird außen auf den Kunststofftank geklebt und misst durch die Wand (bis 10 mm, Metalltanks nur mit Adapter), Tankhöhe 150–2000 mm, oben ca. 1 cm Totzone. Versorgung 8–35 V aus dem Bordnetz, Masse mit dem ESP verbinden. Den 0–5-V-Ausgang über einen Spannungsteiler **10 kΩ / 10 kΩ** an den Pin legen (0–2,5 V, passt zum Messbereich des C3), dazu **100 nF** vom Pin nach Masse. Die Widerstandsausgänge des Gebers bleiben frei, z. B. für eine vorhandene Tankanzeige. Ein abnehmbarer Behälter (Urin einer Trenntoilette) braucht einen Stecker im Kabel. Der dritte Eingang (*Tanks → Schwarz*) meldet zusätzlich `black/full` ab einem einstellbaren Füllstand.

Für Abwasser ist der kapazitive FL die robustere Wahl, weil sich Ablagerungen kaum auf den Messwert auswirken. Beim Wechsel des Gebertyps wird die Grauwasser-Matrix auf die Startwerte des Typs zurückgesetzt. Vor dem Anschluss mit dem Multimeter die Signalspannung bei leerem und vollem Tank prüfen: Liegt sie über ca. 2,5 V, ist ein Spannungsteiler nötig. Bei langer Leitung zum Tank hilft ein abgeschirmtes Kabel, der Glättungsfilter beruhigt den Wert zusätzlich.

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Für dieses Gerät:

1. Reiter **Tanks → Gas**: Sensor aus der Liste „Bluetooth-Geräte in der Nähe“ übernehmen, Flaschengröße und Füllstopp einstellen.
2. Reiter **Tanks → Wasser**: Tankgröße und ggf. Matrix anpassen (Standard: Votronic-Referenzwerte).
3. Optional Reiter **Tanks → Grau**: Grauwasser-Sensor einschalten (Neustart), Gebertyp wählen, Tankgröße einstellen und kalibrieren (Matrix bzw. Leer/Voll einlernen).

## Bedienung

**Live** – oben die Karte *Vorräte* (Frischwasser, Gas), darunter *Abwasser* (Grauwasser, Schwarzwasser). Gezeigt wird nur, was eingeschaltet ist.

| Wasser + Gas (Standard) | Wasser + Gas + Grau- + Schwarzwasser |
| --- | --- |
| <img src="images/tab-live.png" width="240"> | <img src="images/tab-live-all.png" width="240"> |

| Nur Wasser | Nur Gas |
| --- | --- |
| <img src="images/tab-live-water-only.png" width="240"> | <img src="images/tab-live-gas-only.png" width="240"> |

**Einstellungen**

| Wasser | Gas |
| --- | --- |
| <img src="images/tab-water.png" width="240"> | <img src="images/tab-gas.png" width="240"> |

| Grau: Tankelektrode | Grau: Tank-Sensor FL |
| --- | --- |
| <img src="images/tab-grey.png" width="240"> | <img src="images/tab-grey-fl.png" width="240"> |

| Verbindung |
| --- |
| <img src="images/tab-net.png" width="240"> |

Die Bilder zeigen Beispieldaten.

### Sensoren ein- und ausschalten

Frischwasser und Gas sind standardmäßig an, Grauwasser ist aus. Jede Kombination ist möglich:

- **In `config.h`** (Werkseinstellung beim ersten Start):
  ```cpp
  #define WATER_ENABLED         1      // 1 = on, 0 = off
  #define GREY_ENABLED          0      // 1 = on, 0 = off
  #define GAS_ENABLED           1      // 1 = on, 0 = off
  ```
- **In der Web-UI:** oben im Reiter **Tanks** beim jeweiligen Tank gibt es einen Schalter. Danach startet das Gerät neu.

Ein ausgeschalteter Sensor verschwindet von der Live-Seite und aus Home Assistant (die Entitäten werden per MQTT entfernt). Ist Gas aus und kein Tank auf SuperSense oder Simarine (Bluetooth) gestellt, wird Bluetooth gar nicht gestartet.

### SuperSense statt Votronic

Frisch- und Grauwasser können statt des analogen Votronic-Gebers einen **SuperSense**-Tanksensor nutzen. Die Sensoren hängen an der SuperSense-**Empfängerbox** (Bluetooth-Name `SSBT…`, bis zu 4 Sensoren). Im Reiter **Tanks → Wasser** bzw. **Grau** unter **Gebertyp** „SuperSense (Bluetooth)“ wählen, das Gerät startet neu. Danach in der Karte **SuperSense-Box** auf **Suchen** tippen (passende Geräte stehen oben), die MAC übernehmen, die **Sensornummer** (1–4) wählen und speichern.

- Der ESP hält eine Bluetooth-Verbindung zur Box, schickt einmal den Startbefehl und bekommt dann laufend die Werte aller 4 Sensoren. Keine Kopplung, keine PIN. Nutzen beide Tanks dieselbe Box, gibt es nur eine Verbindung.
- Welcher Sensor welcher ist, zeigt **Alle Sensoren** in der Karte: der Wert, der sich beim Füllen ändert (`–` = an diesem Platz kein Sensor).
- **Prozent:** ohne Einstellung gilt Rohwert 2475 = 100 %. Wer genauer will, trägt den **Rohwert leer** und **voll** ein (bei leerem bzw. vollem Tank ablesen), dazwischen wird linear gerechnet. Liter = Prozent × Tankgröße.
- Der Glättungsfilter wirkt auf den Rohwert, die Volt-Matrix wird nicht gebraucht. Ohne neue Werte (länger als 70 s) bleibt der letzte Füllstand stehen, der Status zeigt „Keine Daten“ bzw. „Nicht erreichbar“.
- Solange der ESP verbunden ist, kommt die Hersteller-App meist nicht an den Sensor: **Für App freigeben** trennt die Verbindung für 30 Minuten.
- MQTT: statt `…/voltage` kommen `…/ss_raw`, `…/temperature`, `…/ble_rssi` und `…/ble_state` ([TOPICS.md](../../docs/TOPICS.md#tanks-campertanklevel)).
- Dieselbe Dekodierung nutzt das Plugin `supersense` im [ble-Node](../ble), für Tanks, die nicht am Tanklevel-Node hängen.

### Simarine STR über Bluetooth

Die Radar-Sensoren **STR1**, **STR2** und **STR3** senden ihren Füllstand auf Wunsch laufend per Bluetooth. Der Node hört nur mit, es gibt keine Verbindung und keine Kopplung. Der Sensor braucht dafür nur seine Stromversorgung (8–35 V). Kalibriert wird im Sensor über die App **Simarine Connect**, am Node gibt es nichts einzulernen.

1. In der App den Sensor einrichten: Tankgröße, Tankart, Leer und Voll.
2. In der App über das Zahnrad **Device Management → Broadcast Settings** öffnen und **Broadcast Mode** einschalten (ab Werk aus). Bei **Encryption** eine Stufe wählen, siehe Tabelle. Bietet die App den Punkt nicht an, zuerst die Firmware des Sensors aktualisieren.
3. Die App ganz schließen. Solange sie mit dem Sensor verbunden ist, sendet er nichts.
4. Auf der Webseite des Nodes im Reiter **Tanks** beim jeweiligen Tank (**Wasser**, **Grau** oder **Schwarz**) den **Gebertyp** „Simarine STR1/2/3 (Bluetooth)“ wählen, das Gerät startet neu.
5. In der Karte **Simarine-Sensor** auf **Suchen** tippen, den Sensor übernehmen (Name wie auf dem Aufkleber, z. B. `STR1-1234`), bei Bedarf den Schlüssel eintragen und speichern.

   <img src="images/tab-simarine.png" width="240">
6. Die **Tankgröße** übernimmt der Node vom Sensor und speichert sie. Nur wenn der Sensor keine sendet (z. B. bei High Security), erscheint das Feld *Tankgröße* zum Eintragen. Liter = Prozent × Tankgröße.

Einen Glättungsfilter gibt es bei diesem Gebertyp am Node nicht, er wird in der App eingestellt.

| Encryption in der App | Schlüssel am Node | Was der Node bekommt |
| --- | --- | --- |
| Open | nein | Füllstand, Tankgröße, Tankart. Jeder in der Nähe kann mitlesen |
| Low Security | ja | dasselbe, der Füllstand ist verschlüsselt |
| Medium Security | ja | Füllstand, Tankgröße und Tankart nur kurz nach einer Änderung |
| High Security | ja | nur den Füllstand |

Den Schlüssel zeigt die App unter **Show Encryption Key** (32 Zeichen). Er wird nur im Node gespeichert und auf der Webseite nicht wieder angezeigt. Nach *Regenerate Encryption Key* oder einem Zurücksetzen des Sensors den neuen eintragen. Wer am Sensor später auf Open umstellt, löscht den Schlüssel am Node, sonst nimmt der Node die offenen Werte nicht an.

| Status | Bedeutung |
| --- | --- |
| `Senden ist aus` | Broadcast Mode in der App einschalten |
| `Schlüssel fehlt`, `Schlüssel falsch` | Schlüssel aus der App eintragen |
| `Offen trotz Schlüssel` | Sensor sendet unverschlüsselt, am Node ist noch ein Schlüssel gespeichert |
| `Keine Messung` | Sensor hat noch keinen gültigen Messwert |
| `Keine Daten` | seit über 70 s nichts empfangen: außer Reichweite, ohne Strom oder noch mit der App verbunden |

Bei jeder Störung bleibt der letzte Füllstand stehen. MQTT: statt `…/voltage` kommen `…/ble_rssi` und `…/ble_state` ([TOPICS.md](../../docs/TOPICS.md#tanks-campertanklevel)). Umgesetzt nach der offenen Beschreibung des Herstellers, getestet mit einem STR1 (Open, Medium und High Security).

### Mopeka-Sensoren

Im Reiter **Tanks → Gas** unter **Sensortyp** das passende Modell wählen und speichern:

| Sensortyp | Modelle | Hersteller-ID in der Geräteliste |
|---|---|---|
| Mopeka Pro | Pro Check (auch Lippert BottleCheck), Pro Check Universal, Pro Plus, Pro-200, TD40/TD200 | `0059` |
| Mopeka Standard | Std Check (älteres Modell, auch XL und baugleiche Varianten) | `000D` |

Beim **Standard** rechnet der ESP die Füllhöhe selbst aus den Ultraschall-Echos. Die Schallgeschwindigkeit hängt vom Gas ab, deshalb gibt es dort zusätzlich das Feld **Propan-Anteil**: Deutsche Flaschen sind reines Propan (100 %), Mischgas z. B. 60 %, der Rest wird als Butan gerechnet.

Mopeka misst per Ultraschall die **Füllhöhe in mm** von unten durch die Flaschenwand. Der Füllstand ergibt sich aus „Leer bei“ und „Voll bei“:

| Flaschentyp | Leer | Voll |
|---|---|---|
| Europa 6 kg | 38 mm | 336 mm |
| Europa 11 kg | 38 mm | 366 mm |
| Europa 14 kg | 38 mm | 467 mm |
| USA 20 lb | 38 mm | 254 mm |

Für andere Flaschen „Eigene Werte“ wählen und die angezeigte Füllhöhe einmal mit voller und einmal mit fast leerer Flasche ablesen. Messungen mit schlechter Qualität (z. B. Sensor verrutscht, Flasche fast leer) werden ignoriert, der letzte gute Wert bleibt stehen; die Qualität ist im Tab **Live** und per MQTT sichtbar. Der Inhalt in Litern wird aus Füllstand × Flaschenvolumen × Füllstopp berechnet.

Die Dekodierung der Pro-Sensoren folgt der MIT-lizenzierten Bibliothek [mopeka-iot-ble](https://github.com/Bluetooth-Devices/mopeka-iot-ble), die auch Home Assistant verwendet. Für den Standard ist die Dekodierung eine eigene Umsetzung; das Datenformat ist in der ESPHome-Komponente [mopeka_std_check](https://esphome.io/components/sensor/mopeka_std_check/) dokumentiert.

### Anderer Gassensor

Block **GAS SENSOR DEFINITION** in `config.h` anpassen (Datenquelle, Hersteller-ID/UUID, Byte-Offsets). Die Seite **Tanks → Gas** zeigt die empfangenen Rohbytes mit Offsets, damit sich die Zuordnung leicht finden lässt.

### Batterie des Gassensors

Der ESP scannt **passiv**: Er hört nur die Advertising-Pakete mit, die der Sensor ohnehin regelmäßig sendet. Es gibt keine Scan-Anfragen, keine Verbindung und kein Pairing. Die Batterielaufzeit des Sensors ändert sich dadurch nicht. Ausnahme: Ist ein Tank auf Simarine (Bluetooth) gestellt, fragt der Node die Geräte in der Nähe kurz aktiv ab, bis er Name, Modus und Tankgröße des Sensors kennt, und danach nur bei einer Änderung.

## MQTT

Basis-Topic `camper/tanklevel` (in der Web-UI änderbar): Frischwasser unter `…/water/…`, Grauwasser unter `…/grey/…`, Gas unter `…/gas/…`. Alle Topics und Befehle: **[docs/TOPICS.md](../../docs/TOPICS.md#tanks-campertanklevel)**.

In Home Assistant erscheint **ein** Gerät „Tanklevel Node“ mit allen Entitäten.

**Umstieg von den Einzelprojekten:** Die alten Geräte „Camper Wasserlevel Sensor“ und „Camper Gaslevel Sensor“ bleiben in HA stehen, weil ihre Discovery-Nachrichten retained sind. Zum Entfernen in HA unter *Einstellungen → Geräte* löschen oder die Topics `homeassistant/sensor/camper_water/#`, `homeassistant/switch/camper_water/#` und `homeassistant/sensor/camper_gaslevel/#` mit leerer Nachricht (retained) überschreiben.

## Fehlersuche

### Probleme beim Hochladen

Siehe **[docs/ARDUINO.md → Probleme beim Hochladen](../../docs/ARDUINO.md#probleme-beim-hochladen)** (Firmware und LittleFS).

### WLAN-Probleme

Laufzeit und Grund des letzten Neustarts stehen unter *Einstellungen → Status*, die Zahl der WLAN-Abbrüche mit dem letzten Abbruchgrund im Reiter **Verbindung**. Damit lässt sich unterscheiden:

| Anzeige | Bedeutung | Abhilfe |
| --- | --- | --- |
| Laufzeit springt zurück, Neustart „Brownout“ | Spannung bricht beim Senden ein | Besseres Netzteil, kürzere Leitung, Kondensator an 3,3 V |
| Neustart „Absturz“ / „Watchdog“ | Firmware stürzt ab | Serial Monitor mitlaufen lassen; beim S3 PSRAM-Einstellung prüfen |
| Abbrüche mit `BEACON_TIMEOUT` | Signal zu schwach oder gestört | Sendeleistung senken (8,5 dBm), Abstand zum Router, AP nur als Notfall |
| Abbrüche mit `NO_AP_FOUND` | Router nicht sichtbar / Kanal gewechselt | Router-Kanal fest einstellen, Mesh/Band-Steering prüfen |
| Abbrüche mit `AUTH_EXPIRE`, `4WAY_HANDSHAKE_TIMEOUT` | Anmeldung scheitert | Passwort prüfen, WPA2 statt WPA3 |

**Sendeleistung** (Standard 17,5 dBm) und **Access Point immer an** (Standard an) sind im Reiter **Verbindung** einstellbar. Mit „AP nur als Notfall“ bleibt der eigene Access Point aus, solange das WLAN steht. Erst nach 60 s ohne WLAN geht er an. Das Gerät ist dann über seine IP oder `http://tanklevel-node.local` erreichbar.

### Serieller Monitor

115200 Baud. Befehle: `read`, `scan` (BLE-Geräte), `filter` (Frischwasser-Filter umschalten), `noauth` (Web-Login auf Werks-Login zurücksetzen), `help`.

## Selbst bauen

Fertige Dateien gibt es nur für den ESP32-C3. Eine C3-Datei läuft nicht auf einem ESP32-S3 oder klassischen ESP32; für diese Boards selbst bauen.

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen, erstes Flashen, LittleFS-Plugin und Hilfe bei Upload-Problemen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

| Einstellung | Wert |
| --- | --- |
| Board | ESP32-C3 Super Mini, Flash Size 4MB. ESP32-S3 geht auch (PSRAM passend zum Board, z. B. N16R8 → „OPI PSRAM“) |
| Partition Scheme | ⚠️ **Minimal SPIFFS** – WLAN + Bluetooth ergeben ca. 1,43 MB und passen nicht in die Standard-Partition |
| Zusätzliche Bibliothek | NimBLE-Arduino 2.5.1 |
| Sketch | `camper_tanklevel/camper_tanklevel.ino` |
| Web-Oberfläche | als LittleFS-Image (Plugin siehe docs/ARDUINO.md). **Überschreibt die gespeicherte Konfiguration** (WLAN, MQTT, Matrix); nach einem reinen Firmware-Update nicht nötig |

Vor dem ersten Flashen in `config_local.h` `DEFAULT_OTA_PASSWORD` und `DEFAULT_AP_PASSWORD` setzen. Nach dem Hochladen von Sketch und LittleFS den ESP neu starten, der Access Point `Tanklevel-Node-XXXXXX` erscheint.

## Technik

```
camper_tanklevel/        Sketch für die Arduino IDE (.ino + .cpp/.h)
camper_tanklevel/web/    Quelle der Web-Oberfläche (index.html)
camper_tanklevel/data/   LittleFS-Inhalt: index.html.gz (komprimiert, wird hochgeladen)
```

| Datei | Inhalt |
| --- | --- |
| `config.h` | Pins, Standardwerte, **GAS SENSOR DEFINITION** (Byte-Zuordnung) |
| `water_sensor.cpp` | ADC für Frisch- und Grauwasser, gleitender Mittelwert, Interpolation über die Matrix |
| `gas_sensor.cpp` | NimBLE-Scan, Dekodierung, Geräteliste, Füllstopp |
| `supersense_link.cpp` | Bluetooth-Verbindung zur SuperSense-Empfängerbox (eine je Box, beide Tanks teilen sie bei gleicher MAC), Dekodierung in `supersense_decode.h` (Kopie aus `firmware/_common`) |
| `simarine_link.cpp` | Simarine-Sensoren über Bluetooth (nur mithören), Dekodierung und Entschlüsselung in `simarine_decode.h`, Test auf dem PC: `tests/run.sh` |
| `mqtt_ha.cpp` | MQTT, HA-Discovery, Filter-Schalter |
| `webserver.cpp` | Web-UI (gzip), REST-API, Konfiguration in LittleFS |
| `wifi_manager.cpp` | WLAN mit AP-Fallback (Modem-Sleep für WiFi/BLE-Koexistenz) |
| `fwcheck.*`, `evlog.*` | Prüfung beim Firmware-Upload, Ereignis-Log (Kopien aus `firmware/_common`) |
| `safeguard.*` | Rückfall nach Update, WLAN-Änderung mit Rückweg (Kopie aus `firmware/_common`) |

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md). SuperSense-Protokoll (eigene Umsetzung, kein Code übernommen) nach [adahmen/supersense-homeassistant](https://github.com/adahmen/supersense-homeassistant) (MIT). Simarine-Protokoll (eigene Umsetzung) nach [Simarine/strx-ble-broadcast-protocol](https://github.com/Simarine/strx-ble-broadcast-protocol) (MIT).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
