# Display-Node – 4″- oder 7″-Wandpanel und Webseite

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr). Warnungen am Display und per Pushover können falsch sein, zu spät kommen oder ausbleiben.

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | Guition ESP32-4848S040 (4″) oder ESP32-8048S070C (7″) |
| **Status** | im Test |
| **Basis-Topic** | `camper/display` |
| **Setup-WLAN** | `Display-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/display.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Firmware für das **Guition ESP32-4848S040** (4", 480×480 Touch, ESP32-S3, 16 MB Flash, 8 MB PSRAM), wahlweise für das **ESP32-8048S070C** (7", 800×480, kapazitiver Touch, sonst gleiche Ausstattung; neu, siehe [7"-Panel](#7-panel-esp32-8048s070c)). Das Display hängt fest an der Wand und zeigt alle Camper-Werte gesammelt an; dieselben Seiten gibt es zusätzlich als **Webseite** direkt vom Display – z. B. auf Handy oder Tablet im Bett. Beide werden live über **MQTT** versorgt und können steuern. Reines **Arduino**, ohne ESPHome und ohne Home Assistant als Voraussetzung.

Passt zu den anderen Projekten:

| Gerät | Repo | Standard-Topic |
| --- | --- | --- |
| Frischwasser, Grauwasser, Gas | [tanklevel-node](../tanklevel) | `camper/tanklevel` |
| Ausrichtung (BNO085) | [level-node](../level) | `camper/level` ¹ |
| Truma Combi Heizung | [heater-node](../heater) oder CampMatic-Box, siehe [Heizung über CampMatic](doku/quellen.md#heizung-über-campmatic) | `camper/heater` ² |
| Alde-Heizung (statt Truma) | [alde-node](../alde) am Bedienteil-Bus, siehe [Heizung über den alde-node](doku/quellen.md#heizung-über-den-alde-node) | `camper/alde` |
| Heizung am Truma-iNet-X-Panel (nur Anzeige) | [inetx-node](../inetx), siehe [Heizung am iNet-X-Panel](doku/quellen.md#heizung-am-truma-inet-x-panel) | `camper/heater` |
| MaxxFan (VanTurtle) | [maxxfan-node](../maxxfan) | `camper/maxxfan` |
| Temperaturen (DS18B20) | [temp-node](../temp) | `camper/temp` |
| Batterien (Daly, Ective, BM2 …) | [battery-node](../battery) | `camper/battery` |
| Router (GPS, Mobilfunk) | Teltonika RUT956, siehe [Router-Daten](doku/quellen.md#router-daten-rut956) | frei |
| Zigbee2MQTT & alles andere | eigene Seiten und Kacheln | frei |

¹ Wer noch die Original-Firmware von klehnst nutzt (ab Werk `wowa/level`): dort den MQTT-Prefix auf `camper/level` stellen oder hier unter *Topics der Nodes* `wowa/level` eintragen.
² Bis heater-node 1.0 war der Standard `service/truma`. Ältere Geräte behalten ihre Einstellung; dann hier oder im Heizungs-Web-UI angleichen.

<p>
<img src="docs/display-seiten.png" width="820">
</p>
<p>
<img src="docs/display-warnung.png" width="410">
</p>
<p>
<img src="docs/web-overview.png" width="200"> <img src="docs/web-heizung.png" width="200"> <img src="docs/web-eigene-seite.png" width="200">
</p>

## Funktionen

- **Wandpanel** mit LVGL-Oberfläche: Icon-Leiste unten zum Wechseln der Seiten (oder wischen), deutsche Umlaute und Icons
- **Webseite** mit denselben Seiten, Werte in Echtzeit per WebSocket, für Handy optimiert, hell/dunkel automatisch. Vier feste Bereiche: **Home**, **Steuern**, **Ansehen** und **Einstellungen**; mehrere Seiten eines Bereichs stehen am Laptop als Reiter darüber, am Handy öffnet ein Tipp auf den Bereich ein Menü von unten. **Einstellungen → Nodes** zeigt alle Nodes im Netz (aus `camper/+/status` und `camper/+/info`: online/offline, Version, Signal, Laufzeit, Link zur Webseite, Hinweis auf neue Firmware), die Ereignisse und darunter den freien Arbeitsspeicher des Displays. **Schnell** oben rechts: Helligkeit, Bildschirm, Nachtmodus, Neustart. Einstellungen mit Gruppen als Reitern, Suche und einer gemeinsamen Speichern-Leiste, siehe [Seiten und Kacheln](doku/seiten-und-kacheln.md#einstellungen-webseite). Am Display hat die Systemseite zwei Seiten: Auf der ersten stehen Logo mit Version, QR-Code und Helligkeit, darunter der Knopf **Nodes & Infos** zur zweiten Seite mit Netzwerk, Nodes im Netz und Speicher
- **📡 Eigene Sensoren:** Zigbee-Kontakte und -Klimasensoren direkt vom Gateway (Cluster-Topics, z. B. SMLIGHT) und Bluetooth-Thermometer über OpenMQTTGateway (Govee, Ruuvi, Xiaomi …), siehe [Sensoren](doku/quellen.md#sensoren-zigbee--bluetooth)
- **⚡ Automationen:** Regeln wie „Tür auf → Eingangslicht an, Tür zu → nach 10 s aus, nur wenn dunkel“, siehe [Automationen](doku/warnungen.md#automationen)
- **Display aufwecken:** Ist der Bildschirm gedimmt oder aus, zeigt die Webseite oben den Knopf **💡 Display an**.
- **Feste IP abgesichert:** Eine feste IP, die nicht funktionieren kann (Gateway außerhalb des Netzes, falsches Subnetz), wird beim Speichern abgelehnt. Verbindet sich das Display mit fester IP zwar mit dem WLAN, erreicht aber 3 Minuten lang den MQTT-Broker nicht, schaltet es bis zum nächsten Neustart auf DHCP (Hinweis auf der Systemseite). Unter *System → Nodes & Infos* gibt es außerdem den Knopf *Feste IP aus (DHCP)* – lange drücken, das Display startet mit DHCP neu
- **Links zu den Nodes (nur Webseite):** Unter *Einstellungen → Nodes* hat jeder Node, der seine IP meldet, den Knopf *Webseite*. Weitere Adressen (z. B. Router) unter *Einstellungen → Sensoren & Topics → Weitere Links*; sie stehen unter der Liste der Nodes
- **Anzeigename:** Unter *Einstellungen → Display & Seiten* lässt sich ein Name eintragen (z. B. „Wohnraum“), der oben in der Mitte neben dem Seitentitel steht – am Display und auf der Webseite. Leer = kein Name
- **Übersicht ohne Scrollen:** 3 × 3 Kacheln (Rastergröße einstellbar, siehe *Rastergröße*), Standard: Frischwasser, Grauwasser, Gas, Truma, Level, MaxxFan, Temperatur (bis 3 Sensoren), Batterie (bis 3), jeweils mit Symbol statt Name (siehe *Symbole* unten) und Status (grün „OK“ oder die Warnungen auf dunklem Gelb). Antippen öffnet die jeweilige Seite. **Welche Kachel wo steht, ist frei wählbar** (*Einstellungen → Display & Seiten → Kacheln der Übersicht*): zusätzlich einzelne Batterien (Batterie 1–3 groß), **Klima** (Truma Aventa über den heater-node), **Dachhaube**, Alarm, Kühlschrank, Wasserpumpe, Shelly, Reifendruck, Fahrzeug (von den BLE-Nodes), Uhr/Datum, eigene MQTT-Kacheln aus *Seiten & Kacheln* oder leer. Die Webseite übernimmt dieselbe Reihenfolge
- **Feste Seiten:** Home · Truma · MaxxFan · Level · Temperatur · Batterie · **Wetter** · **Sensoren** (Fenster, Türen und weitere Sensoren) · **Warnungen** · **Licht** · **Schalter** · **Energie** und **Extra** (zwei freie Seiten für später, ab Werk aus) · **Dachhaube** (Heki über den ble-node, ab Werk aus) · **Klima** (Truma Aventa über den heater-node, ab Werk aus) – einzeln abschaltbar und **System** (Netzwerk, IP, Signal, MQTT, Firmware, Laufzeit, Speicher als Liste, dazu QR-Code und Helligkeit). **Name und Symbol** jeder festen Seite (auch System) lassen sich unter *Einstellungen → 🖥 Anzeige → Seiten & Symbolleiste* ändern; sie erscheinen in der Kopfzeile, auf den Kacheln der Übersicht und auf der Webseite
- **Kopfzeile:** Seitenname · Anzeigename · Datum · Uhr. Antippen springt zur Übersicht. Bei Verbindungsproblemen steht dort „WLAN“ bzw. „MQTT“
- **Icon-Leiste unten:** 8 Knöpfe: **Home** und **System** sind immer da, dazu bis zu 6 frei wählbare Seiten (*Einstellungen → Display & Seiten → Symbolleiste*, leer = die ersten 6). Seiten ohne Knopf erreicht man über ihre Kachel auf Home oder durch Wischen, auf der Webseite über die Reiter im Bereich. Die aktive Seite ist hervorgehoben. Die Webseite nutzt dieselbe Auswahl
- **Wetter** von [Open-Meteo](https://open-meteo.com) (kostenlos, ohne Konto): aktuelles Wetter, nächste Stunde, heute und 3 Tage Vorschau. Fester Ort oder GPS per MQTT (z. B. vom Router), siehe [Wetter](doku/wetter.md#wetter)
- **Warnungen:** Temperatur-Alarme von temp-node, Heizungsfehler, Batterie- (mit dem Fehler des BMS im Klartext) und Wetter-Warnungen erscheinen in der Status-Kachel der Übersicht (dunkelgelb) (antippen öffnet die Seite **Warnungen** mit dem vollen Text; auf der Webseite ebenso) und als **dunkelgelbes Band mit Lauftext** in der Kopfzeile. Wer möchte, dass eine neue Warnung das Display einschaltet, setzt unter *Einstellungen → Display & Seiten* den Haken **Neue Warnung schaltet das Display ein** (Standard aus); war es dunkel, springt es dann auf die Übersicht. Optional zusätzlich als **Push-Nachricht** per Pushover
- **Temperatur- und Batterie-Kachel frei belegbar:** unter *Einstellungen → Display & Seiten* für die Temperatur-Kachel bis zu 6 Sensoren (auch eigene Zigbee-/Bluetooth-Sensoren; mehr als 3 wechseln alle 4 s, unten steht „1 / 2“), für die Batterie-Kachel bis zu 3 Batterien aus einer Liste wählen und dahinter das Symbol (Batterie, Starterbatterie, Wohnraum, Sonne, Solarpanel, Fahrzeug, Landstrom, Strom, Thermometer, Kühlschrank, Gefrierfach, Innenraum, Außen, Schlafen, Wasser, Heizung, Bad, Stauraum). Die Kachel zeigt dann Symbol und Wert in dieser Reihenfolge. Leer = alle Temperatursensoren bzw. die ersten 3 Batterien, „Symbol automatisch“ wählt nach dem Namen (z. B. Kühlschrank 🧊, Gefrierfach ❄️, Außen 🌳, Aufbau 🏠, Solar ☀️, Starter 🚗). Meldet ein gewählter Sensor nichts, steht dort „--“
- **Eigene Seiten und Kacheln** für beliebige MQTT-Topics: *Wert*, *Schalter*, *Taster*, *Regler* – erscheinen automatisch auf Display **und** Webseite
- **Topic-Finder:** lauscht z. B. auf `zigbee2mqtt/#`, zeigt alle Geräte mit ihren JSON-Werten; ein Klick legt eine Kachel an (Temperatur, Luftfeuchte, Licht an/aus, Helligkeit …). Mit **Discovery** findet er Geräte, die sich für Home Assistant anmelden (ESPHome, Tasmota, Shelly, zigbee2mqtt …), und macht daraus fertige Wert-, Zustands- oder Schalter-Kacheln – ganz ohne Home Assistant
- **Setup-WLAN** wie bei den anderen Projekten: ohne WLAN-Daten oder nach 1 Minute ohne Verbindung öffnet sich `Display-Node-XXXXXX`, Captive Portal unter `http://192.168.4.1`. Das Display zeigt dazu einen QR-Code zum Verbinden.
- **Stromausfallsicher:** Webseite und Oberfläche stecken in der Firmware, Einstellungen im NVS. Das Dateisystem (FAT) dient nur als Zwischenablage für Updates, eine SD-Karte wird nur gelesen (Ausnahme: die Stellplatz-Liste, wenn eingeschaltet). Strom an → nach ca. 1–2 s läuft alles wieder.
- Bildschirm dimmt bzw. schaltet nach einstellbarer Zeit ab (Helligkeit gedimmt 0 = ganz aus), Berühren weckt (die erste Berührung löst nichts aus). Sofort ausschalten: **Kopfzeile lange drücken**, Knopf **Aus** auf der Systemseite oder *Schnell → Bildschirm aus* auf der Webseite. **Nachtmodus:** in einem Zeitfenster höchstens die Nachthelligkeit (*Einstellungen → Anzeige → Display*, sofort umschalten über *Schnell*)
- **Ruhebild:** Gedimmt (nicht ganz aus) zeigt das Display statt der Seite das VanNode-Logo, groß Uhrzeit und Datum und darunter aktive Warnungen in Gelb auf Schwarz. Alles wandert jede Minute ein paar Pixel, damit nichts einbrennt. Abschalten unter *Einstellungen → Display* mit dem Haken **Gedimmt Ruhebild zeigen** (Standard an); dann bleibt wie bisher die Seite gedimmt stehen
- **Info:** *Über* (am Laptop unten im Menü, am Handy am Ende der Einstellungen) zeigt Logo, Version, Urheber, Lizenz (GPL-3.0 mit Zusatzbedingungen) und die fremden Teile und verwendete Software. Auf dem Wandpanel steht der Vermerk auf der Logo-Karte der Systemseite
- **Startbild:** Beim Einschalten zeigt das Display das VanNode-Logo mit Version und dem aktuellen Schritt (WLAN, Oberfläche), bis die Oberfläche fertig ist (mindestens 1,5 s). Oben auf der Systemseite steht das Logo mit Gerätename und Version
- Uhrzeit per NTP (eingestellter Server, Router, pool.ntp.org); ohne Internet übernimmt die Webseite die Zeit vom Browser (Handy, Tablet oder Rechner; Karte *Uhrzeit*, auch von Hand setzbar), Firmware-Update über die Webseite (`.bin`-Datei, mit Fortschrittsbalken) oder Arduino-IDE-Netzwerkport
- **Gas:** Die Kachel zeigt eine Flasche (Tank-Node oder BLE-Sensor) oder die Summe aller Truma-LevelControl-Sensoren in % und kg. Antippen öffnet die Gas-Seite mit jeder Flasche einzeln.
- **Updates der anderen Nodes über das Display:** *Einstellungen → Nodes* prüft die neuesten Versionen auf GitHub (Knopf oder stündlich), lädt die passende Firmware samt Webseite in den Speicher des Displays (*Update holen*) und gibt sie per *Update starten* an den Node (`camper/<gerät>/cmd/update`). Nie automatisch; braucht Internet am Display und im Node eine Firmware mit Update über das Display (alle Geräte außer Display und omg; alde und Heizung nicht, solange die Heizung läuft).
- **Display aktualisiert sich selbst:** bei *Display* in der Liste der Nodes *Update holen* → *Display aktualisieren* (die passende Datei für 4″ oder 7″, geprüft wie beim Hochladen, Rückfall bei Startproblemen).
- **SD-Karte für Updates (nur 4″) – *experimentell, noch nicht getestet*:** Release-Dateien (`<gerät>-node-<board>-v<version>.bin`, dazu `…-web-v….html.gz` und `…-lang-en-v….json.gz`) in den Ordner `vannode` auf der Karte legen; *Updates prüfen* findet sie auch ohne Internet, *Update holen* nimmt sie dann von der Karte. Beim 7″-Board sind die SD-Pins noch nicht geprüft, dort ist die Karte aus. Ganz optional: ohne Karte geht alles über GitHub wie bisher.
- **Einstellungen sichern und wiederherstellen** als JSON-Datei (ohne Passwörter)
- **Verlauf der letzten 24 h** als Kurven auf der Webseite: Temperaturen, Ladestand bzw. Spannung der Batterien
- **Warnungen für eigene Kacheln**, z. B. Landstrom über eine Zigbee-Messzange: Wert unter/über einer Grenze oder keine Daten mehr
- Eigene MQTT-Topics für Helligkeit, Bildschirm an/aus und Seitenwechsel (z. B. aus Home Assistant)
- **📶 Router (Teltonika, RutOS ab 7.20):** Mobilfunk, Verbindungen, Datenvolumen und GPS direkt über die Web-API des Routers; auf Wunsch schaltet eine Automatik die SIMs nur ein, wenn der WLAN-Uplink kein Internet hat, und nur in freigegebenen Ländern. Merkt sich den Parkplatz mit Ortsnamen, hilft beim Ausrichten der Antenne, zeigt den Datenverbrauch und schreibt auf Wunsch die Stellplätze auf die SD-Karte. Siehe [Router](doku/router.md)
- **Tailscale:** Das Display kann selbst ins Tailnet, Webseite und eigener Broker sind dann von unterwegs erreichbar, siehe [Fernzugriff mit Tailscale](doku/fernzugriff.md#fernzugriff-mit-tailscale)

## Hardware

**Guition ESP32-4848S040** (4"-86-Box-Panel, ST7701S über 16-Bit-RGB, GT911-Touch). Belegung wie in der Arduino_GFX-Vorlage `ESP32_4848S040_86BOX_GUITION`:

| Funktion | GPIO |
| --- | --- |
| Hintergrundlicht | 38 |
| ST7701 SPI (Init) | CS 39, SCK 48, MOSI 47 |
| RGB | DE 18, VSYNC 17, HSYNC 16, PCLK 21 |
| Touch GT911 (I2C) | SDA 19, SCL 45 |

- Bleibt das Bild schwarz oder sind die Farben falsch, in `config.h` `LCD_INIT_TYPE` von `9` auf `1` stellen (ältere Panel-Chargen).
- Hochkant/quer montiert: `LCD_ROTATION` (0–3). Touch dreht mit; falls Tipps trotzdem daneben liegen: `TOUCH_SWAP_XY` / `TOUCH_INVERT_X` / `TOUCH_INVERT_Y`.
- Versorgung im Camper über einen 12→5-V-Wandler auf den 5-V-Eingang des Boards (bzw. die 86-Box-Netzteilvariante nicht an 12 V hängen).

### 7"-Panel (ESP32-8048S070C)

Dieselbe Firmware läuft auch auf dem **ESP32-8048S070C** (7", 800×480 quer, RGB-Panel ohne Init, GT911-Touch). Nur die Variante **C** (kapazitiv); die Variante R (resistiver Touch) wird nicht unterstützt. Belegung wie in der Arduino_GFX-Vorlage `ESP32_8048S070`:

| Funktion | GPIO |
| --- | --- |
| Hintergrundlicht | 2 |
| RGB | DE 41, VSYNC 40, HSYNC 39, PCLK 42 |
| Touch GT911 (I2C) | SDA 19, SCL 20, Reset 38 |

- Fertige Firmware: `display-node-esp32s3-7-v….bin`. In der Arduino IDE `#define DISPLAY_BOARD 2` in `config_local.h` (Vorlage: `config_local.h.example`) und **USB CDC On Boot: Disabled**, sonst wie in der Tabelle unten. Der Touch sitzt auf den USB-Pins 19/20; Flashen und serieller Monitor laufen über den USB-Anschluss mit dem CH340.
- Die Seiten sind dieselben wie am 4", nur breiter. *Home am Display* hat 5 × 3 Plätze (gleiche Kachelgröße), die Sensorseiten 6 Kacheln pro Zeile.
- Rot und Blau vertauscht (je nach Board-Revision): `#define LCD_SWAP_RB 1` in `config_local.h`.
- Flackert oder verrutscht das Bild bei viel WLAN-Verkehr: `#define LCD_BOUNCE_PX (LCD_WIDTH * 10)` (kostet 32 kB internen RAM) oder `LCD_PCLK_HZ` etwas kleiner.
- Nur quer: `LCD_ROTATION` 0 oder 2.

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Für dieses Gerät:

1. Nach dem ersten Flashen zeigt das Display die Seite **System** mit einem QR-Code. Scannen (oder WLAN `Display-Node-XXXXXX`, Passwort `display1234` – in `config.h` ändern) → die Einstellungsseite öffnet sich.
2. **WLAN** eintragen (Suchen-Knopf listet Netze), **MQTT-Broker** = IP des RUT956 → *Einstellungen speichern*. Das Display startet neu und verbindet sich.
3. Danach ist die Webseite unter `http://display-node.local` bzw. der IP erreichbar; die System-Seite am Display zeigt die Adresse auch als QR-Code.
4. Unter **Topics der Nodes** prüfen, ob die Basis-Topics zu deinen Geräten passen (Standard: `camper/tanklevel`, `camper/level`, `camper/heater`, `camper/maxxfan`, `camper/temp`, `camper/battery`, `camper/ble`, `camper/alde`, `camper/inetx`, `camper/io`, `camper/powerstation`; MaxxFan-Port 0/1). Leeres Feld = Gerät nicht vorhanden. Alde-Heizung und IO-Node erscheinen als Gerät mit Kachel und Geräteseite (siehe [Geräte aller Nodes](#geräte-aller-nodes-kachel-klassen)), haben aber keine eigene Seite wie die Truma-Heizung; ihre Home-Assistant-Anmeldungen blendet das Display im Topic-Finder aus.
5. Optional unter **System** den Web-Login auf *Nur im WLAN* oder *Aus* stellen ([Einrichten](../../docs/einrichten.md#login-der-web-oberfläche)).

## Bedienung

Die Bedienung ist auf eigene Seiten aufgeteilt:

| Seite | Inhalt |
| --- | --- |
| [Seiten und Kacheln](doku/seiten-und-kacheln.md) | Wie das Display seine Werte zeigt: Startseite, Kacheln, eigene Seiten und die Einstellungsseite im Browser. |
| [Warnungen und Automationen](doku/warnungen.md) | Wann das Display warnt, wie die Warnung aufs Handy kommt (Pushover) und eigene Regeln. |
| [Wetter](doku/wetter.md) | Wetter für den aktuellen Standort, ohne Konto. |
| [Weitere Quellen](doku/quellen.md) | Werte, die nicht von VanNode-Geräten kommen: Zigbee- und Bluetooth-Sensoren, die CampMatic-Heizungsbox und die Daten des Routers. |
| [Fernzugriff mit Tailscale](doku/fernzugriff.md) | Das Display von unterwegs erreichen, ohne Portfreigabe. |
| [Sichern und Verlauf](doku/sichern.md) | Was das Display beim Sichern zusätzlich mitnimmt, Besonderheiten beim Update und der Verlauf für die Kurven. |

## MQTT

Das Display abonniert `<Basis-Topic>/#` jedes Geräts und die Topics der Kacheln, eigene Topics unter `camper/display` (Helligkeit, Bildschirm, Seite, Markise, Abfahrtscheck). Befehle werden nicht retained gesendet. Was das Display von welchem Gerät liest, welche Befehle es sendet und seine eigenen Topics: **[docs/TOPICS.md](../../docs/TOPICS.md#display-camperdisplay)**.

Beispiel: `mosquitto_pub -h <broker> -t camper/display/cmd/screen -m OFF`

### Eigener Broker (Notfall)

Für einen Camper ohne Router mit MQTT-Broker oder zum Testen kann das Display selbst der Broker sein: *Einstellungen → Verbindung → MQTT-Broker → Eigener Broker im Display (Notfall)*. Ab Werk aus, das Einschalten startet das Display neu. Nur das Display hat diese Funktion.

- Das Display lauscht auf dem eingestellten Port (Standard 1883), sein eigener Client verbindet sich intern. Das Feld *Broker* wird dann nicht gebraucht.
- **Benutzer und Passwort** der MQTT-Einstellungen gelten als Anmeldung für alle Geräte; leer = ohne Anmeldung.
- Bei den anderen Geräten als Broker die **IP-Adresse des Displays** eintragen. Dafür am besten eine feste IP am Display einstellen.
- Unterstützt wird, was VanNode, Zigbee2MQTT und OpenMQTTGateway brauchen: Anmeldung, Letzter Wille (`…/status` = `offline`), gespeicherte Nachrichten (retained), Abos mit `+` und `#`, QoS 0/1/2 beim Empfang (gesendet wird immer mit QoS 0). Bis 16 Verbindungen, 2000 gespeicherte Nachrichten bzw. 1 MB.
- Die gespeicherten Nachrichten liegen nur im Speicher. Nach einem Neustart des Displays senden die Geräte ihre Werte von selbst neu (spätestens beim nächsten Wert bzw. nach dem Neuverbinden).
- Kein Ersatz für einen Broker im Router: Ist das Display aus, haben die anderen Geräte keinen Broker. Steht ein Router mit Broker zur Verfügung (z. B. RUT956), bleibt der Haken aus.
- Stand auf der Systemseite (Display: Zeile *MQTT*; Webseite: *Schnell*) und in den MQTT-Einstellungen: Anzahl Verbindungen und gespeicherte Nachrichten.

### Geräte aller Nodes (Kachel-Klassen)

Jeder VanNode-Node meldet seine Werte per Discovery (`homeassistant/<typ>/<node>/<objekt>/config`, retained). Das Display liest diese Meldungen mit und kennt damit jedes Gerät mit allen Werten, Schaltern, Auswahlen und Tasten, auch neue Plugins und Nodes ohne neue Display-Firmware:

- **BLE-Nodes, battery- und powerstation-node:** jedes Plugin ist ein Gerät (z. B. `camper/ble/fridge`, `camper/ble/rvtech2`, `camper/powerstation/ecoflow`).
- **Alle anderen Nodes** (tanklevel, level, heater, MaxxFan, temp, alde, inetx, io): der ganze Node ist ein Gerät (z. B. `camper/io`). Basis-Topics wie unter *Topics der Nodes*.

Wie eine Kachel aussieht, entscheidet ihre **Klasse** (`tileview.*`):

| Klasse | Wann | Kachel |
| --- | --- | --- |
| Alarm, Kühlschrank, Wasserpumpe, Shelly, Reifendruck, Fahrzeug | bekanntes Plugin (`wipro`, `fridge`, `pump`, `shelly`, `tpms`, `obd`, auch `fridge2` …) | eigene Texte und Farben (z. B. beide Kühlfächer, Alarmgrund) |
| Zwei Werte | mindestens zwei Messwerte | beide gleich groß nebeneinander |
| Wert | ein Messwert | Wert mit Einheit, Symbol nach Art (Temperatur, Batterie, Leistung …) |
| Schalter | kein Messwert, aber ein Schalter oder Kontakt | An / Aus |
| Zustand | sonst | erster Zustand |

- **Kachel:** Unter *Kacheln der Übersicht* (und *Home auf der Webseite*) steht jedes gefundene Gerät als **Gerät: <Name>**. Die bisherigen Kacheln Alarm, Kühlschrank, Wasserpumpe, Shelly, Reifendruck und Fahrzeug bleiben wählbar; sie zeigen das erste Gerät des Plugins, auf jedem BLE-Node (bisher nur auf dem ersten).
- **Geräteseite:** Antippen öffnet eine Seite mit allen Einträgen des Geräts: oben Schalter, Auswahlen und Tasten, darunter die Werte, unten die Diagnose. Die Dachhauben öffnen ihre eigene Seite.
- **Namen:** *Einstellungen → Sensoren & Topics → Gerätenamen*: eigener Name je Gerät, leer = Name vom Node.
- Heizung (Klima-Eintrag), Zahlenfelder und Lichter der Nodes stehen nicht auf der Geräteseite; dafür gibt es die eigenen Seiten (Heizung, MaxxFan …).

### Dachhaube (Heki über den ble-node)

Die Seite **Dachhaube** zeigt den Zustand („Zu“, „Offen 40 %“, „Regen“, „Lüften“, „Öffnet …“) und die Bluetooth-Verbindung des BLE-Node zur Haube. Darunter die vier Voreinstellungen des BLE-Node (**Auf** 100 %, **Zu**, **Regen** 12 %, **Lüften**), die aktive ist hervorgehoben, und ein Regler für die Position. Der Regler folgt der Haube, während sie fährt, aber nicht, solange man ihn anfasst.

Einschalten: *Einstellungen → 🖥 Anzeige → Seiten & Symbolleiste*, Haken bei **Dachhaube** (ab Werk aus). Die kleine Kachel für die Übersicht gibt es unter *Kacheln der Übersicht* → **Dachhaube**; sie zeigt den Zustand bzw. die Öffnung in %, gelb, solange die Haube offen ist. Antippen öffnet die Seite, das geht nur, wenn die Seite eingeschaltet ist. Basis-Topic unter *Topics der Nodes → BLE-Node* (Standard `camper/ble`; leer = kein BLE-Node). **Namen:** Unter *Einstellungen → Sensoren & Topics → Gerätenamen* lassen sich die Hauben umbenennen (Gerät `<BLE-Node>/rvtech` bzw. `/rvtech2`), z. B. „Heki vorne“ / „Heki hinten“. **Zweite Haube:** Meldet ein BLE-Node die zweite Instanz des Plugins (`rvtech2`), erscheinen oben auf der Seite die Knöpfe **Dachhaube 1** / **Dachhaube 2**; Anzeige, Voreinstellungen und Regler gelten dann für die gewählte Haube. Für die Übersicht gibt es zusätzlich die Kachel **Dachhaube 2**, sie öffnet die Seite mit der zweiten Haube.

## Selbst bauen

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen, erstes Flashen, LittleFS-Plugin und Hilfe bei Upload-Problemen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

Das Display weicht von den anderen Geräten ab (16 MB Flash, PSRAM, eigenes Partitionsschema):

| Einstellung | Wert |
| --- | --- |
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled |
| Flash Size | 16MB (128Mb) |
| PSRAM | **OPI PSRAM** |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| Upload Speed | 921600 |
| Zusätzliche Bibliotheken | GFX Library for Arduino 1.6.0, lvgl **9.2.2** |

Für das 7"-Panel: **USB CDC On Boot: Disabled** und `DISPLAY_BOARD 2`, siehe [7"-Panel](#7-panel-esp32-8048s070c).

**Genau lvgl 9.2.2:** In der Bibliotheksverwaltung bei „lvgl“ die Version 9.2.2 auswählen und später nicht aktualisieren. Neuere Versionen (ab 9.3) haben eine geänderte API; der Build bricht dann mit `lvgl 9.2.2 needed` ab und nennt die installierte Version. Abhilfe: Ordner `libraries/lvgl` löschen und 9.2.2 neu installieren.

**LVGL-Konfiguration:** `lv_conf.h` in den Arduino-Bibliotheksordner kopieren, **neben** den Ordner `lvgl` (nicht hinein):

```
~/Documents/Arduino/libraries/lv_conf.h
~/Documents/Arduino/libraries/lvgl/
```

Dann `camper_display/camper_display.ino` öffnen, kompilieren, hochladen. Die Firmware belegt ca. 1,9 MB von 3 MB.

Die Webseite liegt als lesbare Datei in `web/index.html`. Nach Änderungen daran `python3 tools/embed_web.py` ausführen (nur Python-Standardbibliothek, keine venv nötig) – das schreibt `web_ui.h` neu.

**Schriften:** Wer weitere Zeichen oder Icons braucht, trägt sie in `tools/make_fonts.py` ein und führt `python3 tools/make_fonts.py` aus. Das Skript braucht Node.js (`npx` lädt `lv_font_conv` 1.5.3) und die Schriftdateien aus `lvgl/scripts/built_in_font` der LVGL-Bibliothek; sonst nur die Python-Standardbibliothek.

## Technik

### Ordner

```
camper_display/            Sketch für die Arduino IDE
lv_conf.h                  LVGL-Konfiguration (muss in den libraries-Ordner, siehe unten)
tools/embed_web.py         packt web/index.html in web_ui.h
tools/make_fonts.py        erzeugt die Schriften font_de_*.c neu
docs/                      Screenshots
```

| Datei | Inhalt |
| --- | --- |
| `config.h` | Pins, Panel-Variante, Drehung, Standardwerte, `FW_VERSION` |
| `display_hw.*` | ST7701-RGB-Panel, GT911-Touch (ohne Library), Hintergrundlicht, LVGL-Treiber |
| `ui.*` | Display-Oberfläche (alle Seiten) |
| `datastore.*` | zentrale Werte aller Geräte und Kacheln, Topic-Zuordnung |
| `mqtt_client.*` | MQTT, Befehle an die Geräte, Topic-Finder |
| `discovery.h` | Zusammenfassung fremder Home-Assistant-Discovery-Meldungen für den Topic-Finder |
| `web.*`, `web_ui.h`, `web/index.html` | Webserver, WebSocket, Einstellungs-API, Firmware-Update |
| `wifi_manager.*` | WLAN, feste IP, Setup-AP, mDNS, NTP |
| `settings.*` | Einstellungen, Seiten und Kacheln im NVS |
| `notify.*` | Push-Nachrichten per Pushover (eigener Task, HTTPS mit Zertifikatsprüfung) |
| `fwhub.*` | Updates der anderen Geräte: GitHub-Tags prüfen, Firmware in die FAT-Partition laden (`/fw/`), `cmd/update` senden, Fortschritt aus `…/update` |
| `otaprog.*` | Fortschritt des Firmware-Uploads für den Update-Bildschirm |
| `history.*` | 24-h-Verlauf der Temperaturen und Batterien im RAM |
| `rules.*` | Automationen (Regeln, eigener NVS-Bereich) |
| `sensors.*` | Eigene Zigbee- und Bluetooth-Sensoren (eigener NVS-Bereich) |
| `icons.*` | Symbole und Auswahl für die Temperatur- und Batterie-Kachel |
| `weather.*` | Wetter von Open-Meteo (eigener Task), GPS-Position per MQTT, Wetter-Warnungen |
| `depart.*` | Abfahrtscheck: Fahrt aus dem GPS des Routers, Tür, Markise, Kontakte |
| `tailscale.*` | Tailscale: startet microlink, Status und Anmelde-Link für die Webseite |
| `src/microlink/` | [microlink](https://github.com/CamM2325/microlink) 2.3.0 (MIT) mit wireguard-lwip (BSD-3-Clause), Tailscale-kompatibler Client; Herkunft und Anpassungen in `src/microlink/README.md` |
| `font_de_*.c` | Montserrat mit Umlauten + Font-Awesome-Icons, erzeugt mit `tools/make_fonts.py` |
| `logo_img.c` | VanNode-Symbol für Kopfzeile und QR-Code, erzeugt mit `tools/logo/make_logo.py` im Repo |

### Hinweise

- **Speicher:** LVGL legt alle Bildschirm-Objekte im PSRAM an (`lv_mem_psram.cpp`, in `lv_conf.h` `LV_USE_STDLIB_MALLOC = LV_STDLIB_CUSTOM`). Auch der Speicher für verschlüsselte Verbindungen (Updates, Wetter, Pushover, Router) liegt ab 2.45.2 im PSRAM (`tls_psram.cpp`). Der interne RAM bleibt so für WLAN, Web-Server und Tasks frei. Die Zeile *Speicher* auf der Systemseite zeigt den freien internen RAM zuerst.
- **Stack-Größen:** Wetter (`WX_TASK_STACK`) und Pushover (`PUSH_TASK_STACK`) stehen in `config.h`. Den Webserver-Stack (AsyncTCP) setzt die Release-.bin beim Bauen auf 8 kB (`-DCONFIG_ASYNC_TCP_STACK_SIZE=8192` in `build.yml`); in der Arduino IDE bleibt es ohne diesen Schalter bei 16 kB. Die Tailscale-Karte zeigt für alle diese Tasks die Stack-Reserve.

- Der MaxxFan meldet keine Drehzahl zurück. Die Lüfterseite zeigt deshalb nur Online-Status und Auto-Hold; die Stufe wird gesetzt, nicht gelesen.
- PubSubClient verwirft Nachrichten über 4 KB (`MQTT_BUFFER_SIZE`). Große Zigbee-Geräte-JSONs bitte in Zigbee2MQTT nicht unnötig aufblähen.
- Bubble-Richtung: Neigt sich der Punkt falsch herum, im Levelsensor die Montagerichtung prüfen.

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md). Schriften: Montserrat (OFL) und Font Awesome 5 Free (OFL), wie in LVGL enthalten; Tailscale über microlink (MIT) mit wireguard-lwip (BSD-3-Clause).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
