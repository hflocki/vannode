> [!WARNING]
> **IN ENTWICKLUNG.**

# BLE Node

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr). Pumpe und Dachhaube werden aus der Ferne geschaltet – vorher sicherstellen, dass niemand gefährdet wird.

Ein ESP32 als **Bluetooth-Gateway mit Plugins**: Er liest Bluetooth-Geräte im Camper aus bzw. steuert sie und stellt alles über eine Web-Oberfläche und MQTT (mit Home-Assistant-Discovery) bereit. Es wird nichts verdrahtet, nur ein ESP32 mit Strom.

Jedes Gerät ist ein **Plugin**. Welche in die Firmware kommen, legst du in `config.h` bzw. `config_local.h` fest. Neue Bluetooth-Geräte kommen als weiteres Plugin dazu und nutzen den fertigen Rahmen (WLAN, MQTT, Web-Oberfläche, Bluetooth-Verbindung, Updates).

Früher „Toolbox“ und davor ein eigenes Repo (`hflocki/camper_toolbox`), jetzt Teil von VanNode mit derselben Update-Absicherung wie die übrigen Geräte. Ein ESP32 für alle Bluetooth-Geräte im Camper, jedes als Plugin.

**Batterien haben einen eigenen Node.** Daly BMS, Ective BM X und BM2 laufen seit ble 2.5.0 auf dem **[battery-node](../battery)** (`firmware/battery`, M5Stack AtomS3 Lite, Topic `camper/battery`). Beide nutzen denselben Kern und dieselbe Web-Oberfläche aus [`firmware/_common/ble`](../_common/ble) (siehe [Aufbau](#aufbau-gemeinsamer-kern)), haben aber eigene Releases. Dieser Node heißt ab Werk **ble-node** (`camper/ble`, bis 2.5.0 `tool-node` / `camper/tool`, siehe [Umstieg auf 2.5.1](#umstieg-auf-251-tool--ble)); für mehr Geräte reicht ein weiterer ESP mit eigenem Namen und Topic (z. B. `ble2-node`, `camper/ble2`).

Wie die Web-Oberfläche aussieht, zeigt das klickbare Mockup [`docs/mockups/ble.html`](../../docs/mockups/ble.html) (herunterladen und im Browser öffnen).

## Geräte und Plugins

Alle Plugin-Typen sind in der Release-`.bin` enthalten. Ab Werk ist kein Gerät angelegt – in der Web-Oberfläche unter **Geräte** wählst du einen Typ und tippst **+ Gerät hinzufügen**. Das neue Gerät öffnet sich gleich mit seinen Einstellungen; es läuft nach **Jetzt neu starten** (mehrere neue Geräte brauchen nur einen Neustart). **Einstellen** neben jedem Gerät öffnet dessen Einstellungen, **← Alle Geräte** führt zurück zur Liste. Vom selben Typ gehen beliebig viele, sie heißen dann z. B. „Dachhaube“ und „Dachhaube 2“ (IDs `rvtech`, `rvtech2`). **✕** entfernt ein Gerät samt Einstellungen und Einträgen in Home Assistant. Mit dem Schalter lässt sich ein Gerät auch nur vorübergehend ausschalten, die Einstellungen bleiben.

| Typ | Rubrik | Einstellungen in der Web-UI |
| --- | --- | --- |
| Dachhaube RV Tech (Heki-Motorsteuerung; Auf, Zu, Regen, Lüften, Favorit, Favorit speichern, Stopp) | Verbinden | MAC, PIN, Stellungen Regen / Lüften / Favorit in % (je Haube) |
| Wasserpumpe CaraWater (ISP 10/15/20/51, an/aus und Druckstufe; GATT FF00, FFF0 oder FFE0 wird selbst erkannt) | Verbinden | MAC |
| Kühlschrank WCS (Kompressor; Ein/Aus, Zonen einzeln ein/aus, Umluft, Nachtmodus, Soll-Temperatur je Zone, Batterieschutz, Fehlercodes mit Verlauf, Schnellkühlen je Zone, Türheizung, Nachtschaltung nach Uhrzeit) | Verbinden + App-Passwort | MAC, App-Passwort der WCS-App (Werkseinstellung `1234`, leer = `1234`), Fächer *Kühlfach* / *Gefrierfach*, Namen der Zonen (Standard Gefrierfach / Kühlfach), im *Expertenmodus* *Batterieschutz einstellbar* (sonst nur Anzeige der Stufe), UUIDs (Standard Service E530, Write E531, Notify E532; `*` = alle Services) und Abfragebefehl. Keine Bluetooth-Kopplung |
| Alarm Thitronik WiPro III (**nur lesen**) | Verbinden | MAC, PIN normalerweise leer, Kontaktnamen (mit Komma), optional Status-UUID. Reiner Statusmelder: schaltet die Anlage nie scharf/unscharf |
| Fahrzeug: OBD2-Adapter ELM327 / vLinker (**nur lesen**; Standardwerte des Motorsteuergeräts, Fehlercodes lesen) | Verbinden | MAC, Bluetooth-Kanäle (Automatisch), Abfragen nur bei laufendem Motor oder immer, Spannung „Motor läuft ab“, Abfrageintervall, Ruhepause (siehe unten) |
| Tanks: Comworks SuperSense Empfängerbox (bis 4 Sensoren; **nur lesen**) | Verbinden | MAC der Box, je Sensor Tank (Frisch-/Grau-/Schwarzwasser, Gas …), Tankgröße, Anzeige Inhalt / freier Platz, optional Rohwert leer / voll; Aktualisieren im Stand / während der Fahrt (siehe unten) |
| Gas: Truma LevelControl (misst nur auf Anfrage: der Node verbindet sich alle *Messintervall* Sekunden kurz, startet eine Messung und trennt wieder) – *ungetestet* | Verbinden (kurz) | MAC, Messintervall (60–3600 s, Standard 600), Flaschengröße (Sensorwert / 5 kg / 11 kg) |
| Gas: Rotarex DIMES / SRG WAVE | Mithören | MAC, Flaschengröße, Füllstopp |
| Gas: Mopeka Pro (Pro Check, Universal …) | Mithören | MAC, Leer-/Voll-Höhe |
| Gas: Mopeka Standard / Std Check | Mithören | MAC, Leer-/Voll-Höhe, Propan-Anteil |
| Gas: Senso4s Waage (Basic / Plus) – *ungetestet* | Mithören | MAC, Flaschengröße |
| Reifendruck Comworks TireCheck (bis 8 Räder in einem Gerät) | Mithören | je Rad Sensor-MAC und Position, Warnung unter / über (bar) je Achse mit Standardwert |
| Thermometer Govee (H5072, H5074, H5075, H5101, H5102, H5104, H5174, H5177, H5179; Modell wird erkannt; der Scan läuft dafür aktiv, weil z. B. der H5179 seine Werte nur in der Scan-Antwort sendet) | Mithören | MAC, Korrektur Temperatur/Feuchte |
| **Schalter Shelly** (Gen2+: Plus, Pro, Gen3, Gen4, z. B. Plus 1PM, Mini 1PM Gen3; an/aus, Leistung, Spannung, Strom, Energie) über Bluetooth, ohne WLAN am Shelly – *ungetestet* | Verbinden | MAC, Kanal (0–3), Abfrage alle … s (siehe unten) |
| **Thermometer Xiaomi** (LYWSD03MMC, MHO-C401, XMWSDJ04MMC u. a.; Original-Firmware verschlüsselt mit Bindkey, pvvx/ATC-Firmware im eigenen Format `181A` ohne Schlüssel) | Mithören | MAC, Bindkey nur bei Original-Firmware, Korrektur Temperatur/Feuchte (siehe unten) |
| **BTHome-Sensor** (ATC/pvvx-Firmware, Shelly BLU H&T / Door / Button / Motion …, BTHome v2, auch verschlüsselt) | Mithören | MAC, Schlüssel nur bei Verschlüsselung, die Werte werden erkannt (siehe unten) |
| **Eigener BLE-Sensor** | Mithören | MAC, Datenquelle, bis zu 3 Werte mit Stelle und Umrechnung (siehe unten) |

- **Mithören:** Sensoren, die nur senden. Beliebig viele gleichzeitig.
- **Verbinden:** Geräte mit fester Bluetooth-Verbindung. Höchstens **3 gleichzeitig** eingeschaltet (Grenze von NimBLE). Die Web-Oberfläche sperrt weitere, das Gerät prüft es beim Speichern und beim Start noch einmal.
- Insgesamt höchstens **12 Geräte** (Arbeitsspeicher, `MAX_PLUGINS`).
- **Mehr Geräte?** Einfach einen zweiten BLE-Node nehmen und ihm in der Web-Oberfläche (Reiter **MQTT**) ein eigenes Topic geben, z. B. `camper/ble2`. Home Assistant führt ihn dann als eigenes Gerät (`camper_tool2`).
- **Gas ist optional:** Im VanNode-System liest [`tanklevel`](../tanklevel) Gas und Tanks, Display und Pocket-Node nehmen die Werte von dort. Die Gas-Plugins hier sind für alle, die nur Bluetooth-Geräte haben und mit einem einzigen ESP auskommen wollen. Ihre Werte stehen unter `camper/ble/<gas>/…` und erscheinen in Home Assistant, nicht am Display.
- **Update von 1.3 / 1.4:** Eingeschaltete Plugins (z. B. die Dachhaube) werden beim ersten Start als Geräte übernommen, mit allen Einstellungen. Die leeren Plätze aus 1.4 verschwinden.
- Einzelne Typen weglassen (kleinere Firmware): in `config_local.h` z. B. `#define PLUGIN_MOPEKA_STD 0`.

### Batterien

Die Batterie-Plugins (Daly, Ective, BM2) sind ab 2.5.0 nicht mehr in dieser Firmware, sondern im eigenen **[battery-node](../battery)**. Wer sie bisher auf einem ble-node hatte: Nach dem Update werden diese Geräte beim Start übersprungen (`Unknown device … skipped` im Seriellen Monitor), erscheinen nicht mehr in der Web-Oberfläche und fallen beim nächsten Speichern aus der Konfiguration. Auf dem battery-node neu anlegen; ihre alten Einträge in Home Assistant von Hand löschen.

### BTHome-Sensor

[BTHome](https://bthome.io) ist ein offenes Funkformat: jeder Wert im Paket trägt eine Kennung (Temperatur, Feuchte, Batterie, Tür offen, Taster …). Das Plugin zerlegt das Paket selbst, eingestellt wird nur die MAC.

1. Gerät **BTHome-Sensor** hinzufügen, **Suchen** und den Sensor wählen (passende Geräte senden den Dienst `FCD2` und sind mit „✔ passt“ markiert).
2. Nach dem Neustart erscheinen die Werte, sobald das erste Paket kommt. Sie stehen dann unter **Erkannte Werte** (z. B. `01,02,03,0C`), damit Home Assistant sie auch nach einem Neustart gleich kennt. Zum Neu-Erkennen das Feld leeren und speichern.
3. Werte unter `camper/ble/<id>/<wert>`, z. B. `…/bthome/temperature`, `humidity`, `battery`, `voltage`; Tür, Fenster, Bewegung … als `ON`/`OFF`; Taster als Text (`press`, `double_press`, `long_press` …).

- **ATC/pvvx** (Xiaomi LYWSD03MMC u. a.): im Telink-Flasher *Advertising type* **BTHome** wählen (Werkseinstellung neuerer Versionen), Anleitung zum Flashen und Alternative: [Thermometer Xiaomi](#thermometer-xiaomi).
- **Verschlüsselte** Sensoren (z. B. Shelly BLU mit Verschlüsselung in der Shelly-App): den Schlüssel (32 Hex-Zeichen) unter **Schlüssel** eintragen. Ohne Schlüssel zeigt die Live-Seite „Verschlüsselt: Schlüssel fehlt“, bei falschem Schlüssel „Falscher Schlüssel“. Wiederholte alte Pakete (gleicher oder kleinerer Zähler) werden verworfen; kommt 10 Minuten kein gültiges Paket, nimmt der Node den Zähler neu an (z. B. nach Batteriewechsel).
- Höchstens 8 Werte je Sensor (`BTHOME_VALUES`).

### Thermometer Xiaomi

Für die Xiaomi-Thermometer (Mijia LYWSD03MMC, MHO-C401, XMWSDJ04MMC u. a.), wahlweise mit der **Original-Firmware** oder mit der freien Firmware von [pvvx](https://github.com/pvvx/ATC_MiThermometer) bzw. ATC. Das Modell und das Format erkennt das Plugin selbst.

| | Original-Firmware | pvvx-/ATC-Firmware |
| --- | --- | --- |
| Vorbereitung | Bindkey auslesen (siehe unten), Sensor bleibt unverändert | einmal umflashen (siehe unten) |
| Bindkey im Plugin | nötig | leer lassen |
| Sendet | etwa alle 10 Minuten, Temperatur, Feuchte und Batterie einzeln | alle paar Sekunden, alles in einem Paket, zusätzlich Batteriespannung |
| Luftfeuchte | ganze Prozent | 0,01 % |

**Original-Firmware: Bindkey auslesen.** Die Original-Firmware verschlüsselt ihre Werte (MiBeacon v4/v5). Der Schlüssel dafür (Bindkey) lässt sich mit dem Telink-Flasher auslesen, eine bebilderte Anleitung (englisch, für ESPHome; der Bindkey gilt genauso hier) gibt es bei [ariloq.com](https://ariloq.com/en/blog/esphome-xiaomi-mijia-thermometer-esp32).

1. Den Sensor (falls noch nicht geschehen) in der App **Xiaomi Home** koppeln, danach die App schließen.
2. Den [Telink-Flasher](https://pvvx.github.io/ATC_MiThermometer/TelinkMiFlasher.html) in Chrome oder Edge öffnen (Web Bluetooth, z. B. am Laptop oder Android-Handy; Safari und Firefox gehen nicht). Bluetooth einschalten, der Sensor liegt daneben und hat eine frische Batterie.
3. **Connect** klicken, den Sensor (`LYWSD03MMC` …) wählen und warten, bis „Connected“ erscheint.
4. **Do Activation** klicken. Im Feld *Mi Bind Key* erscheint der Bindkey (32 Hex-Zeichen), zusammen mit der MAC notieren.
5. Im ble-Node **Thermometer Xiaomi** hinzufügen, **Suchen**, den Sensor wählen und den Bindkey unter **Bindkey** eintragen.

- Die Aktivierung trennt den Sensor von der Xiaomi-Home-App. Wird er dort neu gekoppelt, ändert sich der Bindkey.
- Die Live-Seite zeigt „Verschlüsselt: Bindkey fehlt“, „Falscher Bindkey“ (Zeichen oder MAC prüfen) oder „Alte Verschlüsselung“ (ältere Modelle mit MiBeacon v2/v3: hier pvvx flashen).
- Nach dem Speichern dauert es bis zu 10 Minuten, bis alle Werte da sind.

**pvvx-Firmware flashen (ohne Bindkey).** Geht ohne Kabel über Bluetooth im Browser:

1. Im Telink-Flasher (wie oben) **Connect** und beim ersten Mal **Do Activation**.
2. Unter *Custom Firmware* die vorgeschlagene Datei für das Modell wählen und **Start Flashing**. Nicht unterbrechen (etwa eine Minute), danach startet der Sensor neu und heißt `ATC_xxxxxx`.
3. Erneut **Connect** und in den Einstellungen *Advertising type* wählen:
   - **Custom** (pvvx-Format, Dienst `181A`) → im ble-Node **Thermometer Xiaomi**, Bindkey leer, oder
   - **BTHome** (Werkseinstellung neuerer Versionen) → im ble-Node **[BTHome-Sensor](#bthome-sensor)**.
   *Encrypted beacon* aus lassen, mit **Send Config** übernehmen.

Zurück zur Original-Firmware geht ebenfalls über den Flasher.

Werte unter `camper/ble/<id>/temperature`, `humidity`, `battery`, `rssi` (wie beim Govee-Thermometer).

### Shelly über Bluetooth

Shelly-Geräte ab Gen2 (Plus, Pro, Gen3, Gen4) lassen sich über Bluetooth schalten, ohne dass der Shelly im WLAN ist, z. B. für Licht oder Pumpe an einem Shelly Plus 1PM. Der Node nutzt dafür die von Shelly veröffentlichte Bluetooth-Schnittstelle (RPC über GATT).

1. Gerät **Schalter: Shelly …** hinzufügen, **Suchen** und den Shelly wählen (Name beginnt mit „Shelly“).
2. **Kanal:** 0 bei Geräten mit einem Ausgang, beim 2PM 0 oder 1. **Abfrage alle:** wie oft Zustand und Leistung geholt werden (Standard 30 s).
3. Nach dem Neustart: Schalter in der Live-Ansicht, in Home Assistant und per MQTT (`…/cmd/shelly/output/set` mit `ON`/`OFF`).

- Bluetooth muss am Shelly an sein, ebenso der RPC-Dienst über Bluetooth (Shelly-App → Einstellungen → Bluetooth). Ein Shelly mit **Passwort** lässt sich so nicht schalten, die Live-Seite zeigt das an.
- Belegt einen der 3 Verbindungsplätze.
- *Ungetestet* – noch an keinem echten Shelly ausprobiert. Rückmeldungen bitte mit dem Ereignis-Log des Geräts.

### Eigener BLE-Sensor

Viele einfache Sensoren (Thermometer, Füllstand, Kontakte …) verbinden sich nicht, sondern funken alle paar Sekunden ein kurzes Datenpaket mit ihren Messwerten an festen Stellen. Mit diesem Plugin trägst du die Stellen selbst ein – ganz ohne neue Firmware:

1. Gerät **Eigener BLE-Sensor** hinzufügen, **Suchen** und den Sensor in der Liste wählen.
2. **Datenquelle:** *Herstellerdaten* (die Rohdaten beginnen nach den 2 Bytes der Hersteller-ID, wie in nRF Connect) oder *Service-Daten* einer UUID, z. B. `181A`.
3. Auf der Live-Seite unter **Rohdaten** stehen die empfangenen Bytes mit ihren Positionen (`0: 56 34 12 38  4: C1 A4 5C 08 …`).
4. Je Wert eintragen: **Name**, **Stelle** (0 = erstes Byte), **Länge** (1, 2 oder 4 Byte), **mit Vorzeichen** (für Werte unter null), **höchstes Byte zuerst** (selten, meist aus), **Faktor** und **Offset** (Wert = Rohzahl × Faktor + Offset), **Nachkommastellen**, **Einheit** und **Art** (Temperatur, Luftfeuchte … – für Symbol und Statistik in Home Assistant).

Beispiel: Xiaomi-Thermometer LYWSD03MMC mit der Firmware von pvvx (Service-Daten `181A`):

| Wert | Stelle | Länge | Vorzeichen | Faktor | Einheit | Art |
| --- | --- | --- | --- | --- | --- | --- |
| Temperatur | 6 | 2 Byte | ja | 0,01 | °C | Temperatur |
| Luftfeuchte | 8 | 2 Byte | nein | 0,01 | % | Luftfeuchte |
| Batterie | 12 | 1 Byte | nein | 1 | % | Batterie |

Die Stellen eines Sensors findest du mit nRF Connect (Werte am Sensor ändern und schauen, welche Bytes sich bewegen) oder in Projekten wie Theengs Decoder und ESPHome. **Verschlüsselte Sensoren** (z. B. Victron, Xiaomi mit Original-Firmware) lassen sich so nicht lesen. Werte erscheinen unter `camper/ble/<id>/v1` … `v3`, Home Assistant bekommt je Wert eine Entität mit dem eingetragenen Namen.

### OBD2-Adapter (Fahrzeug)

Liest Werte des Basisfahrzeugs über einen OBD2-Adapter mit **Bluetooth LE** und ELM327-Befehlssatz: günstige ELM327-BLE-Adapter oder Adapter mit STN-Chip wie der **vLinker MC+** (im BLE-Modus). Adapter nur mit klassischem Bluetooth (SPP) gehen nicht, der ESP32-C3 kann nur BLE.

- **Nur lesen:** Das Plugin fragt Werte und Fehlercodes ab (OBD2 Mode 01 und 03). Es löscht keine Fehler und ändert nichts am Fahrzeug.
- **Werte:** Alles, was das Fahrzeug als Standardwert meldet: Drehzahl, Geschwindigkeit, Kühlwasser, Öl, Tankfüllstand, Verbrauch, AdBlue (Füllstand, Temperatur, Konzentration), Motorlast, Außen- und Ansaugluft, Saugrohr- und Luftdruck, Luftmasse, Drosselklappe, Spannung, Laufzeit, Kilometerstand, Motorkontrollleuchte und Fehlercodes. Dazu die Bordspannung, die der Adapter selbst misst. Welche Werte ein Fahrzeug liefert, fragt das Plugin beim ersten Kontakt ab; nur diese erscheinen in Home Assistant.
- **Fahrzeug:** *Standard* passt für alle Fahrzeuge (Protokoll wird gesucht). *Fiat Ducato (Euro 6)* stellt fest CAN 29 Bit / 500 kBit/s ein (`ATSP7`), fragt AdBlue (`0185`, `019B`) direkt beim Steuergerät 01, das diese Werte liefert (sonst antworten zwei Steuergeräte gleichzeitig und die Antwort ist unbrauchbar), nimmt „km seit Fehler löschen“ (`0131`) nur vom Motorsteuergerät und berechnet den Verbrauch aus der Kraftstoffmasse (`019D`). Die Ducato-Werte stammen aus den Erkenntnissen von [Moormerlander/ESPHome-BLE-OBD](https://github.com/Moormerlander/ESPHome-BLE-OBD) (an einem Ducato mit 9-Gang-Automatik geprüft, ohne SGW-Bypass); ältere Baujahre sind ungeprüft. Ob ein Ducato AdBlue meldet, zeigt sich nach dem ersten Kontakt (Entität `adblue`).
- **Weitere Herstellerwerte** (DPF, Diesel bei Fahrzeugen ohne Standardwert) brauchen eigene Abfragen je Fahrzeug. Sie kommen als Fahrzeugprofile dazu, sobald sie an einem echten Fahrzeug bestätigt sind. Zum Ausprobieren gibt es den Testbefehl (unten).
- **Starterbatterie schonen:** Ab Werk fragt das Plugin das Fahrzeug nur bei laufendem Motor ab (Bordspannung ab „Motor läuft ab“, Standard 13,2 V, bzw. Drehzahl). Fahrzeuge mit **intelligenter Lichtmaschine** kommen im Leerlauf nicht über 13 V (Ducato: 12,3–12,6 V); dort *Motor erkennen an: Drehzahl* wählen. Dann fragt der Node das Steuergerät jede Minute nach der Drehzahl; zwischendurch gilt die Ruhepause wie unten. Ist der Motor 30 s aus, hört es auf; nach 2 Minuten trennt es die Bluetooth-Verbindung für die **Ruhepause** (Standard 2 min), damit der Adapter schlafen kann, und schaut danach wieder nach. *Abfragen: Immer, wenn das Steuergerät antwortet* liest auch bei Zündung an und stehendem Motor, z. B. den Tankfüllstand.
- **Bluetooth-Kanäle:** *Automatisch* nimmt die Kanäle, die der Adapter anbietet; das Log zeigt nach dem Verbinden alle Dienste. Klappt das nicht, einen der bekannten Aufbauten wählen (FFF0, FFE0, 18F0, Vgate / vLinker) oder *Eigene UUIDs* eintragen.
- **Fahrzeug scannen** (Knopf in der Karte, in Home Assistant unter Diagnose, oder `camper/ble/cmd/obd/scan/set` mit `PRESS`): Bei laufendem Motor (oder Zündung an) fragt der Node mit eingeschalteten Headern, welche Steuergeräte antworten, welche Werte jedes einzelne meldet und welches Steuergerät Diesel, Verbrauch, AdBlue und Kilometer liefert. Dauert etwa 10–30 s. Der Bericht steht im Geräte-Log und unter `camper/ble/obd/scan`; wer ein neues Fahrzeugprofil möchte, schickt diesen Text mit Fahrzeug, Baujahr und Euro-Norm. Der Scan liest nur und enthält keine Fahrgestellnummer.
- **Testbefehl** (nur per MQTT): `camper/ble/cmd/obd/raw/set` mit einem Adapter-Befehl, z. B. `ATRV` oder `0105`. Die Antwort steht im Geräte-Log und unter `camper/ble/obd/raw`. `04` (Fehler löschen) wird abgelehnt. Nach Versuchen mit `ATSH…` (anderes Steuergerät) mit `ATSH7DF` (11 Bit) bzw. `ATSHDB33F1` (29 Bit, Ducato) zurückstellen oder den Adapter neu verbinden.

## Hardware

**ESP32-C3 Super Mini** oder **ESP32-S3** (z. B. DevKitC-1) – beide baut die CI: `ble-node-esp32c3-v<version>.bin`, `ble-node-esp32s3-v<version>.bin`. Der S3 hat mehr Arbeitsspeicher als der C3 und ist die bessere Wahl, wenn viele Bluetooth-Geräte gleichzeitig verbunden sind. Den M5Stack AtomS3 Lite gibt es ab 2.5.0 nur noch als [battery-node](../battery). Klassischer ESP32 geht ebenso (selbst bauen). Es wird nichts angeschlossen. Der ESP sollte in Bluetooth-Reichweite der Geräte sitzen, für die Dachhaube also oben im Fahrzeug.

## Sprache der Webseite

Die Webseite auf dem Gerät ist auf Deutsch. Für Englisch gibt es eine eigene Datei: `ble-node-web-en-v….html.gz` aus dem Release (oder selbst gebaut mit `python3 tools/web/pack_web.py --lang en --out seite-en.html.gz ble`) auf der Karte *Firmware- & Web-Update* hochladen, ohne Neustart. Zurück auf Deutsch: die normale `ble-node-web-v….html.gz` hochladen. Die Sprache steckt in der Datei, `UI_LANG` in `config_local.h` hat dafür keine Wirkung mehr.

Die deutsche Seite enthält kein Wörterbuch mehr und ist dadurch rund 17 kB kleiner: Der Speicher für die Webseite (LittleFS) ist auf dem ESP32-C3 nur 128 kB groß, und beim Hochladen liegen alte und neue Seite kurz gleichzeitig darin. Die `-full.bin` für die Erstinstallation enthält die deutsche Seite; wer Englisch will, lädt danach die englische hoch.

Die englische Seite übersetzt im Browser auch die Texte, die das Gerät schickt (Zustände, Einstellungen, Fehlermeldungen). Einstellungen, MQTT-Topics und Home-Assistant-Namen bleiben unverändert. Was noch nicht im Wörterbuch steht, bleibt Deutsch. Lizenz- und Haftungstext auf der Karte *Über VanNode* bleiben im deutschen Original.

## Arduino IDE

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen, erstes Flashen, LittleFS-Plugin und Hilfe bei Upload-Problemen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

| Einstellung | Wert |
| --- | --- |
| Boards | ESP32-C3 Super Mini, ESP32-S3 (mehr Speicher für mehrere Bluetooth-Geräte) |
| Release-Dateien | `ble-node-esp32c3-…`, `ble-node-esp32s3-…` – passend zum Board nehmen |
| Zusätzliche Bibliothek | NimBLE-Arduino 2.5.1 |
| Sketch | `ble_node/ble_node.ino` |
| Web-Oberfläche | einmalig über das Upload-Formular (`http://<ip>/` → `data/index.html.gz`), danach Updates unter **System → Firmware- & Web-Update** |

Ohne eingetragenes WLAN öffnet der ESP das Setup-WLAN `BLE-Node-XXXXXX` (Passwort `blenode1234`), die Seite liegt dann unter `http://192.168.4.1`. Ab Werk heißt der Node `ble-node` mit Topic `camper/ble`; ein zweiter bekommt unter **MQTT** eigenen Namen und Topic (z. B. `ble2-node` / `camper/ble2`).

## Bluetooth-Geräte einrichten

**MAC-Adresse und PIN werden in der Web-UI eingetragen**, in den Einstellungen des jeweiligen Plugins, nicht in `config_local.h`.

1. Plugin aktivieren (Standard bzw. `config_local.h`) und flashen.
2. Web-UI → Plugin → **„Suchen“** → Gerät aus der Liste wählen (übernimmt die MAC).
3. Hat das Gerät eine **PIN** (Dachhaube): eintragen (1–6 Ziffern, auch `000000`), dieselbe wie in der Hersteller-App.
   Der **Kühlschrank** braucht keine Bluetooth-Kopplung, aber das **App-Passwort** der WCS-App (Werkseinstellung `1234`, Feld leer = `1234`). Ohne richtiges Passwort sendet er keine Werte; bei falschem Passwort zeigt der Status „Passwort falsch“, und das Plugin wartet, bis das Passwort in den Einstellungen geändert wird.
4. **Handy-App trennen** (App schließen oder Bluetooth am Handy aus): Die Geräte erlauben nur eine Verbindung. Später kann das Handy über **„Bluetooth für App freigeben“** wieder ran (endet nach 30 min von selbst).

| Status | Bedeutung / was tun |
| --- | --- |
| `Nicht erreichbar` | Gerät nicht in Reichweite oder noch mit dem Handy verbunden |
| `Kopplung fehlgeschlagen` | PIN falsch oder Gerät noch an ein Handy gekoppelt. Mit PIN probiert die Firmware nacheinander fünf Kopplungsarten (Secure Connections, Legacy, Legacy nach der Dienstsuche, ohne Anfrage, wie das ESP32-+-HM-10-Beispiel); klappt keine, wartet sie 5 Minuten, damit die anderen Geräte weiterlaufen |
| `PIN nötig?` | Gerät verlangt eine Kopplung, aber keine (oder eine falsche) PIN eingetragen |
| `Falsches Gerät?` | Erwartete Bluetooth-Dienste nicht gefunden – andere MAC gewählt? |
| `Warte auf Daten` | Verbunden, aber noch keine Werte. Kühlschrank: im Log nachsehen, ob „Password ok“ kommt |
| `Verbunden` | Alles in Ordnung |

## MQTT / Home Assistant

Basis-Topic `camper/ble` (in der Web-UI änderbar). Jedes Plugin hat eigene Topics unter `camper/ble/<plugin>/…`, Befehle unter `camper/ble/cmd/<plugin>/<key>/set`. Dazu `…/status` (Last Will) und `…/info` (Diagnose) wie bei allen Geräten. Alle Topics und Befehle der Plugins (Dachhaube, Pumpe, Kühlschrank, WiPro, OBD2, Thermometer …): **[docs/TOPICS.md](../../docs/TOPICS.md#ble-node-camperble)**.

**Dachhaube:** Die Stellungen für Regen, Lüften und Favorit stellst du je Haube in den Einstellungen ein (zweite Haube `rvtech2` mit eigenen Werten und Topics `…/cmd/rvtech2/…`): **Stellung Regen** (Standard 12 %), **Stellung Lüften** (0 = Lüften-Funktion der Haube, jedes Drücken verlängert die Lüftzeit; sonst fester Wert in %), **Stellung Favorit** (0 = in der Haube gespeicherter Favorit, dann gibt es „Favorit speichern“; sonst fester Wert in %, „Favorit speichern“ entfällt). Die Knöpfe in der Karte zeigen den eingestellten Wert.

**Kühlschrank:** Die Topics heißen nach der Zone (`…1` = Zone 1, `…2` = Zone 2); welches Fach vorhanden ist, legen die Schalter *Kühlfach* und *Gefrierfach* fest: beide an = zwei Zonen (Zone 1 Gefrierfach, Zone 2 Kühlfach), nur eins an = eine Zone (Zone 1). Die Felder *Name Zone 1/2* ändern nur die Anzeige (leer = Gefrierfach / Kühlfach, bei einer Zone der Name des Fachs). Die Namen erscheinen in der Karte und in den Home-Assistant-Namen. Die letzten 5 Fehler stehen in der Karte unter „Letzte Fehler“ und als JSON in `…/fridge/errors`. Mit *Nachtschaltung automatisch* schaltet der Node zur Zeit *Nachtmodus ab* (Standard 22:00) den Nachtmodus ein – die Umluft geht dabei von selbst aus – und zur Zeit *Nachtmodus bis* (Standard 08:00) wieder aus und die Umluft ein. Geschaltet wird nur zu diesen Zeiten, von Hand Geschaltetes bleibt bis zur nächsten Zeit; ist der Kühlschrank zur Schaltzeit nicht verbunden, wird nachgeholt, sobald er wieder da ist. Die Uhrzeit kommt per NTP (Zeitzone `TIME_ZONE` in `config.h`).

**Alarm WiPro III** (nur lesen): Die Namen der Kontakte stellst du im Feld **„Kontaktnamen“** ein (mit Komma getrennt); leer bleibt es bei „Kontakt 0“ usw. Das Plugin schaltet die Anlage nie scharf oder unscharf. Es hält die Bluetooth-Verbindung zum Alarm-Modul; mit „Bluetooth für App freigeben“ lässt es die Thitronik-App ran. Dein iPhone und die Apple Watch sind davon nicht betroffen, deren Bluetooth läuft unabhängig.

**SuperSense** (nur lesen): Der Node verbindet sich mit der SuperSense-Empfängerbox (Bluetooth-Name `SSBT…`), schickt einmal den Startbefehl und bekommt dann laufend Füllstand und Temperatur aller bis zu 4 Sensoren. Keine Kopplung nötig. Je Sensor Tank und Tankgröße einstellen; Sensoren auf „nicht benutzt“ erscheinen nicht in Home Assistant. Ohne weitere Angaben gilt Rohwert 2475 = 100 %; genauer wird es mit **Rohwert leer** und **voll** (aus der Live-Ansicht bei leerem bzw. vollem Tank ablesen). Mit „Bluetooth für App freigeben“ kommt die Hersteller-App wieder an die Box. In der Live-Ansicht stehen alle 4 Sensoren als gleich große Kacheln mit Tankbild, Prozent, Litern und klein darunter dem aktuellen Rohwert; je Sensor lässt sich unter **Anzeige** wählen, ob die Kachel den Inhalt oder den noch freien Platz zeigt (z. B. beim Abwassertank; MQTT sendet immer den Füllstand). **Aktualisieren im Stand / während der Fahrt:** Die Box sendet von selbst, der Node mittelt die Füllstände über das Intervall und zeigt bzw. sendet sie erst dann (Standard 10 s im Stand, 5 min während der Fahrt, damit schwappendes Wasser keine Warnungen am Display auslöst). Als Fahrt gilt „Motor läuft“ eines OBD-Adapters an diesem Node oder der Abfahrtscheck des Displays (`camper/display/driving`). Dieselbe Dekodierung (`supersense_decode.h` aus `firmware/_common`) nutzt auch der [Tanklevel-Node](../tanklevel), dort ersetzt ein Sensor der Box den Votronic-Geber.

**Truma LevelControl** (nur lesen): Der Sensor misst nur auf Anfrage. Der Node verbindet sich deshalb alle *Messintervall* Sekunden (Standard 10 min), liest das Kennwort des Sensors, startet eine Messung, liest nach 3 s den Wert und trennt wieder. Zwischen den Messungen ist der Verbindungsplatz frei, zählt aber zu den höchstens 3 Geräten mit Verbindung. „Jetzt messen“ in der Live-Ansicht oder in Home Assistant startet sofort eine Messung. *Flaschengröße*: Bei *5 kg* oder *11 kg* wird die Gasmenge aus dem Füllstand in % berechnet, bei *Sensorwert* (Standard) kommt sie vom Sensor. Während der Truma-App-Nutzung „Bluetooth für App freigeben“ einschalten. Protokoll nach [HAOS-Truma-Levelcontrol-Integration](https://github.com/cyclemat/HAOS-Truma-Levelcontrol-Integration) (GPL-3.0).

**Senso4s** (nur mithören): Füllstand in % direkt von der Waage, Inhalt aus der Flaschengröße. Meldet die Waage einen Zustand statt eines Werts (nicht bereit, Batterie leer, Bewegung), bleibt der letzte Füllstand stehen. Funkformat nach [senso4s_ble](https://github.com/ksanislo/senso4s_ble) (Apache-2.0).

**Reifendruck** (Comworks TireCheck, nur mithören): Ein Gerät deckt bis zu 8 Räder ab. Sensoren, die der Node empfängt, aber noch keinem Rad zugeordnet sind, stehen in der Live-Ansicht mit MAC und Druck: MAC kopieren, unter Einstellungen bei einem freien Rad eintragen und die Position wählen. In Home Assistant heißen die Werte nach der Position („Vorne links Druck“). Die Sensoren senden im Stand selten; ein Rad gilt 30 Minuten nach dem letzten Wert als aktuell. Die Grenzen „Warnung unter / über“ gibt es je Achse (Vorder-, Mittel-, Hinterachse, Anhänger vorne / hinten, Reserverad); welche Achse gilt, ergibt sich aus der Position des Rads. Bleibt eine Achse auf 0, gilt der Standardwert. Je Rad meldet `…/tpms/rN_alarm` die Warnung, `…/tpms/warning` fasst alle zusammen. In der Bluetooth-Liste stehen zugeordnete Sensoren mit ihrer Position (die Sensoren senden selbst keinen Namen). Erkannt werden beide Sendeformate der TireCheck-Sensoren (Dienstdaten FAF0 / EEFD und Herstellerdaten).

**OBD2-Adapter** (nur lesen): Es kommen nur die Werte, die das Fahrzeug meldet. Fehlercodes neu lesen mit `…/cmd/obd/read_dtc/set`.

In Home Assistant erscheint ein Gerät „BLE Node“ (WLAN, Status) und je Plugin ein eigenes Gerät, die Dachhaube als Abdeckung (`cover`).

### Umstieg auf 2.5.1 (tool → ble)

Bis 2.5.0 hieß der Node `tool-node` mit Topic `camper/tool` und Firmware-Kennung `toolbox`. Seit 2.5.1 heißt alles **ble**:

1. **Einmal über die Arduino IDE flashen** (per USB ohne *Erase All Flash* oder über den Netzwerk-Port): Die Update-Seite von 2.5.0 und älter nimmt die neue Datei nicht an, weil die Kennung jetzt `ble` statt `toolbox` ist. Danach `data/index.html.gz` hochladen. Alle weiteren Updates gehen wieder über die Web-Oberfläche.
2. Beim ersten Start stellt der Node gespeicherte Standardnamen selbst um: `camper/tool` → `camper/ble`, `camper/tool2` → `camper/ble2` …, `tool-node` → `ble-node`, `tool2-node` → `ble2-node` …, dazu das alte Toolbox-Topic `camper/toolbox` → `camper/ble`. Selbst gewählte Namen bleiben.
3. Das **Display ab 2.21.5** stellt seine Topics genauso um (`camper/tool…` → `camper/ble…`). Ältere Displays: unter *Einstellungen → Topics der Geräte* von Hand ändern.
4. **Aufräumen:** Home Assistant legt den Node als `camper_ble` neu an. Die alten retained Topics und HA-Einträge löschen: `python3 tools/mqtt/clean.py --host <broker> camper/tool homeassistant/+/camper_tool` (venv, siehe [tools/mqtt](../../tools/mqtt)) bzw. die alten Geräte in Home Assistant entfernen.

Noch ältere Stände (Toolbox bis 1.2.x, Topic `camper/toolbox`) springen direkt auf `camper/ble`.

### Dachhaube am Display

Ab display-node 2.10.3 hat das Display eine eigene Seite **Dachhaube** und eine kleine Kachel für die Übersicht (beide ab Werk aus, einschalten unter *Einstellungen → Anzeige*). Sie lesen `camper/ble/rvtech/…` und senden die Voreinstellungen und die Position an `camper/ble/cmd/rvtech/…`. Eigene Kacheln dafür braucht es nicht mehr; wer sie angelegt hat, kann sie löschen.

- Basis-Topic am Display: *Einstellungen → Topics der Geräte → BLE-Node* (Standard `camper/ble`). Weitere BLE-Nodes trägst du bei *BLE-Node 2* und *BLE-Node 3* ein; die Dachhaube wird auf jedem davon gefunden.
- Eine zweite Haube (`rvtech2`) kennt das Display noch nicht, ebenso der Abfahrtscheck.

## Aufbau (gemeinsamer Kern)

Kern und Web-Oberfläche teilt sich der ble-node mit dem [battery-node](../battery): Das Original liegt in [`firmware/_common/ble`](../_common/ble) (`src/core/` mit `main.cpp` für `setup()`/`loop()`, `web/index.html`). `python3 tools/common/sync_common.py` kopiert den Ordner in beide Sketches, danach `python3 tools/web/pack_web.py`. In `ble_node/src/core/` und `ble_node/web/` nichts von Hand ändern (CI prüft mit `--check`). Was ein Node kann, steht nur in seiner `config.h` (Plugin-Schalter, `NODE_TITLE`, Gerätename, Topic) und in seinem `src/plugins/`. Eine Änderung am Kern heißt: beide Nodes bekommen eine neue Version.

## Neues Plugin schreiben

1. Neue Datei `src/plugins/plugin_<name>.cpp`, Klasse von `Plugin` ableiten (`src/core/plugin.h`): Einstellungen `fields()`, HA-Entitäten `entities()`, MQTT-Werte `publish()`, Befehle `command()`, Web-Karte `live()`. Für Geräte mit Verbindung gibt es `BleLink` (`src/core/ble_link.h`), für passive Sensoren `onAdvertisement()`.
2. Fabrik `Plugin* create<Name>(uint8_t index)` am Ende der Datei.
3. `config.h`: Schalter `PLUGIN_<NAME> 1` und in `CT_BLE_PASSIVE` bzw. `CT_BLE_LINKS` aufnehmen.
4. `firmware/_common/ble/src/core/registry.cpp` (dann `sync_common.py`): Fabrik deklarieren und eine Zeile in `TYPES` (Typ-ID, Name in der Web-UI, Bluetooth-Art). Danach steht der Typ unter „+ Gerät hinzufügen“ zur Auswahl.
5. Topics in `docs/TOPICS.md` eintragen, Plugin-Tabelle oben ergänzen.

Die Web-Oberfläche baut Karten, Knöpfe und Einstellungen aus `live()` und `fields()` selbst und braucht in der Regel keine Änderung. Selten gebrauchte Felder (z. B. UUIDs) mit `fieldExpert(FLD_…(…))` kennzeichnen: Sie erscheinen erst mit dem Schalter *Expertenmodus*.

## Serieller Monitor

115200 Baud. Befehle: `read` (alle Werte), `scan` (Bluetooth-Geräte in der Nähe), `noauth` (vergessenen Web-Login auf `admin` / `admin` zurücksetzen), `help`.

**Ohne USB-Kabel:** Jedes verbindende Gerät (Dachhaube, Pumpe, Kühlschrank …) hat auf seiner Seite unter *Geräte* eine Karte **Log** mit „Log herunterladen“ und „Log leeren“. Darin stehen dieselben Zeilen wie im seriellen Monitor (Verbindung, Kopplung, GATT-Tabelle, empfangene Daten), bis 8 kB je Gerät, seit dem letzten Neustart. Bei Problemen: Log leeren, Fehler abwarten, herunterladen und schicken.

**Reiter Debug** (einschalten unter *System → Debug*, ohne Neustart): Zustand des Nodes (Speicher, BLE-Advertisements, WLAN, MQTT), Zustand aller Geräte und das Log jedes Geräts in einem Fenster, das alle 3 s mitläuft. **Herunterladen** speichert das Log des gewählten Geräts, **Alle herunterladen** alle Geräte-Logs in einer Datei – das ist die einfachste Art, einem Entwickler alles auf einmal zu schicken.

Für eine Fehlermeldung den Monitor vom Einschalten an mitschneiden, bis das Problem auftritt (beim Kühlschrank mindestens 3 Minuten). Dort stehen u. a. Verbindungsaufbau und Trennungsgrund (`Reason 0x…`), das Ergebnis der Kopplung (`Security: …`), alle Dienste des Geräts (`GATT table:`) und die ersten empfangenen Pakete (`RX … bytes`). Den Log als Text schicken, MAC-Adressen dürfen geschwärzt werden.

## Sicheres Update, Ereignisse und Rückfall

Jede Firmware hat eine Kennung (`CAMPER-FW:ble:<version>:<chip>;`, bis 2.5.0 `toolbox`, siehe [Umstieg auf 2.5.1](#umstieg-auf-251-tool--ble)) und dieselbe Absicherung wie alle VanNode-Geräte (`fwcheck.*`, `evlog.*`, `safeguard.*` aus `firmware/_common`):

- **Prüfung beim Update** (Tab **System → Firmware- & Web-Update**): Die installierte Version steht dabei. Eine gewählte Datei wird schon im Browser und beim Hochladen im Gerät geprüft. Abgelehnt werden eine `.merged.bin`, Firmware für ein anderes Gerät oder einen anderen Chip und zu große Dateien. Firmware aus dem alten Repo (ohne Kennung) geht nur mit „Ohne Kennung hochladen“.
- **Ereignisse:** Start mit Grund, WLAN und MQTT, Uploads mit Ergebnis, Rückfall, gespeicherte Einstellungen. Bleibt bei Neustart, Absturz und Update erhalten, nicht bei Stromausfall.
- **Rückfall nach Update:** Hat eine neue Firmware nach 5 Minuten kein WLAN oder startet sie mehr als dreimal neu, startet wieder die vorherige.
- **WLAN-Änderung mit Rückweg:** Klappt ein geänderter WLAN-Zugang nach dem Neustart etwa 1 Minute lang nicht, kommen die alten Daten zurück.

Ein Update ersetzt nur das Programm: WLAN, MQTT, Login, Plugin-Einstellungen (MAC, PIN …) und Bluetooth-Kopplungen bleiben erhalten.

**Umstieg vom alten Repo:** Die alte Firmware (0.1.x) prüft nichts und meldet bei Fehlern nur „Update failed“. Die neue `.bin` (`ble-node-esp32c3-…`) über das alte Update-Feld hochladen, danach `data/index.html.gz`. Die `.merged.bin` nur per USB.

## Versionen

Die laufende Version steht in der Web-Oberfläche des Geräts. Alle Änderungen je Version: [CHANGELOG.md](CHANGELOG.md) (steht auch im jeweiligen GitHub-Release).

## Fertige Firmware

Wird im Haupt-Repo per GitHub Actions gebaut, Tag `ble-v<version>`, Dateien `ble-node-esp32c3-v<version>.bin` und `ble-node-esp32s3-v<version>.bin`. Siehe [Fertige Firmware](../../docs/entwickeln.md#releases).

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md). Fremde Teile: Dachhauben-Protokoll aus [rvtech-hacs](https://github.com/C64Axel/rvtech-hacs) (MIT, [LICENSE-rvtech-MIT](LICENSE-rvtech-MIT)), Pumpen-Protokoll (eigene Umsetzung, kein Code übernommen) nach [toms2k84/Blackforest-Vanlife-SmartCamper](https://github.com/toms2k84/Blackforest-Vanlife-SmartCamper) (Ordner `carawater-isp-ble`, MIT: Schaltbefehl `AA 39`, Statusrahmen `AA 45`), [geierwally1978/carawater-isp15-ble](https://github.com/geierwally1978/carawater-isp15-ble) (keine Lizenzangabe: Telemetrie `AA 93`, Status-Bits, Prüfsumme, Umrechnung) und der ersten HA-Integration carawater_isp15 eines Community-Mitglieds. SuperSense-Protokoll (eigene Umsetzung, kein Code übernommen) nach [adahmen/supersense-homeassistant](https://github.com/adahmen/supersense-homeassistant) (MIT).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.

