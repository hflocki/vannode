<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo/vannode-logo-dark.svg">
    <img src="docs/logo/vannode-logo.svg" alt="VanNode" width="420">
  </picture>
</p>

# VanNode

Elektronik für den Camper, die über **MQTT** zusammenspielt: Tanks, Temperaturen, Batterien, Heizung, Dachlüfter, Dachhaube, Ausrichtung und zwei Displays. Jedes Gerät ist ein ESP8266/ESP32 mit eigener **Arduino**-Firmware, eigener Web-Oberfläche und Home-Assistant-Discovery. Die Geräte und Displays reden direkt über den Broker miteinander, z. B. den MQTT-Broker des LTE-Routers. Home Assistant kann mitlesen, muss aber nicht laufen.

> **Nutzung auf eigene Gefahr.** VanNode ist ein unentgeltliches Hobbyprojekt ohne Gewähr und ohne Haftung und keine Sicherheitseinrichtung. Lies den [Haftungsausschluss](#haftungsausschluss--nutzung-auf-eigene-gefahr), bevor du etwas nachbaust oder einbaust.

## Warum?

Angefangen hat alles mit Home Assistant und ESPHome. Für den Camper wurde mir das mit der Zeit zu viel: ein Server, der immer laufen muss, damit irgendetwas angezeigt wird, eine YAML-Konfiguration pro Gerät, Updates, die nebenbei etwas verändern, und viele Teile, die alle zusammenpassen müssen. Ein Fahrzeug ist oft tagelang ohne Netz und nur mit Batterie unterwegs, da wollte ich etwas Einfacheres und Robusteres.

Deshalb gilt hier:

- **Jedes Gerät funktioniert für sich allein** – mit eigener Web-Oberfläche zum Einstellen und Anschauen, auch ohne Display und ohne Server.
- **MQTT ist die einzige Verbindung.** Der Broker läuft ohnehin auf dem Router. Displays lesen direkt vom Broker.
- **Home Assistant ist eine Option, keine Voraussetzung.** Discovery ist eingebaut, wer HA nutzt, bekommt alle Geräte automatisch.
- **Updates über den Browser**, mit Prüfung der Datei und Rückfall auf die alte Firmware, wenn etwas schiefgeht.

Das ist keine Kritik an ESPHome oder Home Assistant – beide sind großartig. Für dieses eine Fahrzeug passte ein schlankerer Aufbau einfach besser.

```mermaid
flowchart LR
  subgraph sens["Sensoren"]
    direction TB
    tank["tanklevel<br/>Wasser, Grau, Gas"]
    temp["temp<br/>DS18B20, Alarme"]
    level["level<br/>BNO085, Keile"]
    omg["omg<br/>BLE-Thermometer"]
  end
  subgraph clim["Klima"]
    direction TB
    heater["heater<br/>Truma Combi"]
    alde["alde<br/>Alde 3020 HE / 3030"]
    fan["maxxfan<br/>Dachlüfter"]
  end
  subgraph ble["Bluetooth – gemeinsamer Kern"]
    direction TB
    bat["battery<br/>Daly · Ective · BM2 · JBD · JK · LiTime · Victron"]
    eco["ecoflow<br/>Powerstation Delta 2 Max"]
    tool["ble<br/>Dachhaube · Pumpe<br/>Kühlschrank · Thermometer"]
    more["ble2 / ble3<br/>(optional)"]
  end
  broker(("MQTT-Broker<br/>z. B. RUT956"))
  subgraph ui["Anzeige"]
    direction TB
    display["display<br/>Wandpanel + Webseite"]
    rb["pocket<br/>M5Stack Core2"]
    ha["Home Assistant<br/>(optional)"]
  end
  sens --> broker
  clim <--> broker
  ble <--> broker
  broker <--> ui
```

## Geräte

| Ordner | Hardware | Aufgabe | Basis-Topic |
| --- | --- | --- | --- |
| [`firmware/tanklevel`](firmware/tanklevel) | ESP32-C3 | Frischwasser + Grauwasser (Votronic), Gasflasche (BLE) | `camper/tanklevel` |
| [`firmware/temp`](firmware/temp) | ESP8266 / ESP32-C3 | bis zu 8 DS18B20 (Kühlschrank, Gefrierfach …) mit Alarm-Grenzwerten | `camper/temp` |
| [`firmware/io`](firmware/io) | ESP32-C3 | Relais (GPIO, 74HC595, MCP23017/PCF8574), Eingänge, DS18B20 und Analogwerte, alles in der Web-Oberfläche eingerichtet | `camper/io` |
| [`firmware/ble`](firmware/ble) | ESP32-C3 / ESP32-S3 | **ble-node**: Bluetooth-Geräte als Plugins – Dachhaube RV Tech (Heki), Wasserpumpe CaraWater, WCS-Kühlschrank, Alarm WiPro III und OBD2-Adapter (nur lesen), Comworks-Tanks (SuperSense) und -Reifendruck (TireCheck), Thermometer Govee / BTHome, optional Gas (DIMES, Mopeka, Senso4s, Truma LevelControl) und eigene BLE-Sensoren; weitere Nodes als `camper/ble2` … | `camper/ble` |
| [`firmware/battery`](firmware/battery) | M5Stack AtomS3 Lite | **battery-node**: Batterien per Bluetooth (Daly BMS, Ective BM X, BM2, JBD, JK-BMS, LiTime/Redodo) und Victron Instant Readout (SmartShunt/BMV, Solarregler, Orion), Status-LED; gleicher Kern und gleiche Web-Oberfläche wie `ble` ([`firmware/_common/ble`](firmware/_common/ble)), eigene Releases | `camper/battery` |
| [`firmware/ecoflow`](firmware/ecoflow) | ESP32-S3 | **ecoflow-node**: EcoFlow-Powerstation Delta 2 Max (auch Delta 2) per Bluetooth ohne Cloud – Ladestand, Leistungen, Restzeit, AC/USB/12 V schalten, Ladegrenzen, AC-Ladeleistung, Energiereserve; gleicher Kern wie `ble`, eigene Releases, in Entwicklung (noch ungetestet) | `camper/ecoflow` |
| [`firmware/heater`](firmware/heater) | ESP32 + LIN-Transceiver | Truma Combi / Vario Heat als iNet Box am CP Plus | `camper/heater` |
| [`firmware/alde`](firmware/alde) | ESP32 + LIN-Transceiver | Alde Compact 3020 HE, 3030 und 3030 Plus: liest den Heizbus passiv (Raum, Glykol, Warmwasser, Gas, Heizstab …) und setzt optional Sollwert, Gas, Heizstab und Warmwasser über den Bedienteil-Bus, in Entwicklung (basiert auf [alde-3020he-lin](https://github.com/Mellowgroup-dk/alde-3020he-lin) und [alde_3030_plus](https://github.com/daviddootson/alde_3030_plus), MIT) | `camper/alde` |
| [`firmware/maxxfan`](firmware/maxxfan) | ESP32-C3 + VanTurtle | MaxxFan-Dachlüfter | `camper/maxxfan` |
| [`firmware/level`](firmware/level) | ESP32 + BNO085 oder MPU-6050 | Längs-/Querneigung und Keilhöhe für jedes Rad (basiert auf dem [Levelsensor von klehnst](https://github.com/klehnst/ESP32-Adrafruit-BNO085-HomeAssistant-Caravan-Levelsensor-MQTT), MIT) | `camper/level` |
| [`firmware/omg`](firmware/omg) | ESP32 / ESP32-C3 | Bluetooth-Thermometer (Govee, Ruuvi, Xiaomi …) über OpenMQTTGateway | `camper/OMG` |
| [`firmware/display`](firmware/display) | Guition ESP32-4848S040 oder ESP32-8048S070C | 4"- oder 7"-Wandpanel + gleiche Webseite fürs Handy, zeigt und steuert alles, Wetter, Warnungen, Pushover | `camper/display` |
| [`firmware/pocket`](firmware/pocket) | M5Stack Core2 | kleines mobiles Akku-Display mit Magnet (Cockpit, Küche, beim Wasserfüllen): Ausrichtung, Wasser, Gas, Temperaturen, Batterien; bis 1.5.8 „Road Buddy“ | `camper/pocket` (nur Empfänger) |

Nicht in diesem Repo: **Router-Daten (GPS, Mobilfunk)** sendet der RUT956 selbst per MQTT, siehe [Router-Daten im Display-README](firmware/display/README.md#router-daten-rut956).

Jedes Gerät hat seine eigene Seite mit Hardware, Einrichtung und Bedienung – im Ordner des Geräts oder auf der [Website](https://hflocki.github.io/vannode/geraete/). Wie die Web-Oberflächen aussehen, zeigen die [klickbaren Mockups](https://hflocki.github.io/vannode/mockups/index.html).

## Loslegen

Du brauchst nicht alle Geräte. Fang mit einem an – jedes funktioniert allein.

1. **[Erstes Gerät](docs/start.md)** – Schritt für Schritt, ohne Vorwissen
2. **[Flashen](docs/flasher.md)** – einmal per USB, am einfachsten mit dem [Web-Flasher](https://hflocki.github.io/vannode/flasher.html) im Browser
3. **[Einrichten](docs/einrichten.md)** – Setup-WLAN, WLAN und Broker, Passwörter ab Werk

## Doku

Die ganze Doku gibt es auch als Website: **[hflocki.github.io/vannode](https://hflocki.github.io/vannode/)**.

| Du willst … | Seite |
| --- | --- |
| ein Gerät kennenlernen, anschließen und bedienen | `firmware/<gerät>/README.md` (Tabelle oben) |
| wissen, was alle Geräte gemeinsam haben: Update, Rückfall, Sicherung, Ereignisse, Ersatz-Broker, Home Assistant | [Betrieb](docs/betrieb.md) |
| selbst kompilieren, mit eigenen Passwörtern in `config_local.h` | [Selbst bauen](docs/ARDUINO.md) |
| ein Topic nachschlagen | [MQTT-Topics](docs/TOPICS.md) |
| ein neues Gerät bauen, ein Release machen, Mockups erzeugen | [Entwickeln](docs/entwickeln.md) |
| eine schnelle Antwort | [Häufige Fragen](docs/fragen.md) |

## Geplant – bei Bedarf melden

Diese Erweiterungen sind vorgesehen, aber noch nicht umgesetzt. Ob und wann sie kommen, ist offen. Wer eins der Geräte hat und es braucht (und beim Testen hilft), meldet sich bitte über ein [Issue](https://github.com/hflocki/vannode/issues).

| Gerät | Erweiterung |
| --- | --- |
| tanklevel-node | Gasflaschen mit **Senso4s** und **Truma LevelControl** als Gasquelle, damit Display und Pocket-Node sie wie DIMES und SuperSense zeigen (im ble-node lassen sie sich schon lesen) |
| ble-node | Dieselheizungen **Vevor / Hcalory** und Kompressor-Kühlbox **Alpicool** (anzeigen und steuern) |

## Danke

Mein Dank geht an **mot flash** für das Testen und die Anregung, die BLE-Plugins für die Dachhaube RV Tech, den Kühlschrank WCS und die Wasserpumpe CaraWater zu bauen.

## Bitte um Nennung

VanNode ist ein Hobbyprojekt mit viel Arbeit dahinter. Wenn du Code, Protokolle oder Ideen daraus
für dein eigenes Projekt nutzt – auch privat –, nenne bitte VanNode mit Link auf
<https://github.com/hflocki/vannode>. Das ist eine Bitte, keine Lizenzbedingung. Wer Code aus
VanNode weitergibt, muss die Hinweise ohnehin stehen lassen (siehe [Lizenz](#lizenz)).

Zum Kopieren:

Für eine README (Markdown):

```markdown
Basiert auf / angeregt durch [VanNode](https://github.com/hflocki/vannode) von hflocki.
```

Für Quellcode:

```c
// Based on / inspired by VanNode by hflocki - https://github.com/hflocki/vannode
```

Für einen Forenbeitrag oder eine Videobeschreibung:

```text
Idee / Protokoll aus VanNode von hflocki: https://github.com/hflocki/vannode
```

Danke!

## Buy me a coffee

Wenn dir VanNode nützt und du Danke sagen möchtest, kannst du mir gern einen Kaffee spendieren. Die
Spende ist völlig freiwillig: Sie ist ein Dankeschön, keine Bezahlung. Sie kauft keinen Support,
keine Funktionen, keine Antwortzeit und keine andere Leistung, und VanNode bleibt für alle gleich, ob
sie spenden oder nicht.

[![Buy me a coffee](https://img.buymeacoffee.com/button-api/?text=Buy%20me%20a%20coffee&emoji=&slug=hflocki&button_colour=FFDD00&font_colour=000000&font_family=Cookie&outline_colour=000000&coffee_colour=ffffff)](https://www.buymeacoffee.com/hflocki)

Oder direkt: [buymeacoffee.com/hflocki](https://www.buymeacoffee.com/hflocki)

## Haftungsausschluss – Nutzung auf eigene Gefahr

VanNode ist ein privates Hobbyprojekt, unentgeltlich und ohne Geschäftstätigkeit. Es überwacht und
schaltet echte Technik im Fahrzeug (Heizung, Gas- und Wassertank, Wasserpumpe, Dachhaube und
Dachlüfter, Batterien). Fehler in Software, Einstellungen, Hardware oder Einbau können Geräte, das
Fahrzeug oder andere Sachen beschädigen und Menschen gefährden.

- Nachbau, Einbau und Nutzung erfolgen vollständig auf eigene Gefahr und eigene Verantwortung.
- VanNode ist keine Sicherheitseinrichtung. Es ersetzt weder die Steuerungen und Schutzfunktionen
  der Hersteller noch Gas-, CO- oder Rauchmelder, das Frostwächter-Ventil oder regelmäßige
  Kontrollen. Angezeigte Werte und Warnungen können falsch sein, zu spät kommen oder ausbleiben –
  verlass dich nicht darauf.
- Arbeiten an Gasanlage, 230 V und Fahrzeugelektrik nur durch Fachkundige, unter Beachtung der
  geltenden Vorschriften und der Anleitungen der Hersteller. Der Anschluss an fremde Geräte kann
  deren Garantie, Gewährleistung oder Zulassung gefährden.
- Soweit gesetzlich zulässig, haftet der Autor nicht für Schäden jeder Art, die aus der Nutzung von
  VanNode, seiner Dokumentation oder damit gebauter Geräte entstehen oder daraus, dass sie nicht
  genutzt werden können (siehe auch Abschnitte 15 und 16 der GNU GPL v3). Unberührt bleibt nur die
  Haftung, die gesetzlich nicht ausgeschlossen werden kann, insbesondere bei Vorsatz und grober
  Fahrlässigkeit, bei Verletzung von Leben, Körper oder Gesundheit und nach zwingendem
  Produkthaftungsrecht, soweit es anwendbar ist.

## Marken

Produkt- und Firmennamen in diesem Projekt – zum Beispiel Truma, Combi, CP Plus, CaraWater, Daly,
Ective, JBD, JK-BMS, LiTime, Redodo, Victron, EcoFlow, Senso4s, Govee, Mopeka, MaxxFan, Heki, Votronic, Xiaomi, M5Stack, Espressif, Guition, SMLIGHT,
Teltonika und Home Assistant – sind Marken oder eingetragene Marken ihrer Inhaber. Sie stehen hier
nur, um passende Geräte zu benennen. VanNode hat keine Verbindung zu diesen Inhabern und wird von
ihnen weder unterstützt noch geprüft oder empfohlen. Die Protokolle stammen aus öffentlichen
Open-Source-Projekten oder wurden nur ermittelt, damit die Geräte zusammenarbeiten
(Interoperabilität).

## Lizenz

VanNode steht unter der **GNU General Public License Version 3** ([`LICENSE`](LICENSE)) mit
zusätzlichen Bedingungen nach Abschnitt 7 ([`NOTICE.md`](NOTICE.md)):

- der Urhebervermerk „Copyright © 2026 hflocki“, der Link zum Projekt und die Lizenzangaben, die die
  Geräte anzeigen (Karte „Über VanNode“ auf allen Geräte-Webseiten, Display-Info, Wandpanel), bleiben
  in allen Kopien und veränderten Fassungen erhalten;
- veränderte Fassungen müssen als solche gekennzeichnet sein und dürfen nicht als eigenes Werk
  ausgegeben werden;
- Name und Logo „VanNode“ sind nicht Teil der Lizenz: Forks brauchen einen eigenen Namen und ein
  eigenes Logo ([`NAME-UND-LOGO.md`](NAME-UND-LOGO.md)).

Verkaufen erlaubt die GPL, wenn der vollständige Quellcode und diese Hinweise mitgegeben werden.

Fremde Teile behalten ihre Lizenz. Die vollständige Liste, nach Node sortiert, steht nur zentral in der [`NOTICE.md`](NOTICE.md); die Geräte verlinken in der Karte „Über VanNode“ dorthin. Kurzüberblick:

| Ordner | Fremde Teile |
| --- | --- |
| `firmware/heater` | Protokoll-Logik aus [esphome-truma_inetbox](https://github.com/skrebber/esphome-truma_inetbox) und Timer aus [esphome-truma](https://github.com/havanti/esphome-truma) (GPL-3.0), Test-Mitschnitte aus [WomoLIN](https://github.com/muccc/WomoLIN) (GPL-3.0) |
| `firmware/alde` | LIN-Dekodierung aus [alde-3020he-lin](https://github.com/Mellowgroup-dk/alde-3020he-lin) (Code MIT, Dokumentation CC BY 4.0), Protokoll des Bedienteil-Busses aus [alde_3030_plus](https://github.com/daviddootson/alde_3030_plus) (MIT), Prüfsummen-Erkennung nach [esphome-alde-3020](https://github.com/holdestmade/esphome-alde-3020) (MIT) |
| `firmware/battery` | Batterie-Protokolle (Daly, Ective, BM2, JBD, JK-BMS, LiTime) und Test-Mitschnitte aus [aiobmsble](https://github.com/patman15/aiobmsble) (Apache-2.0), Victron Instant Readout nach [victron-ble](https://github.com/keshavdv/victron-ble) (Unlicense) |
| `firmware/ecoflow` | Protokoll, Wertestrukturen, Befehle und Schlüsseltabelle nach [ha-ef-ble](https://github.com/rabits/ha-ef-ble) (Apache-2.0), Schlüsseltausch nach [ESP32-Ecoflow-BLE](https://github.com/lollokara/ESP32-Ecoflow-BLE) (GPL-3.0), lokales Binden nach [ecoflow-bluetooth](https://github.com/arselzer/ecoflow-bluetooth) (MIT) |
| `firmware/ble` | Dachhauben-Protokoll aus [rvtech-hacs](https://github.com/C64Axel/rvtech-hacs) (MIT), Pumpen-Protokoll nach [toms2k84/Blackforest-Vanlife-SmartCamper](https://github.com/toms2k84/Blackforest-Vanlife-SmartCamper) (MIT) und [geierwally1978/carawater-isp15-ble](https://github.com/geierwally1978/carawater-isp15-ble) (eigene Umsetzung, kein Code übernommen), SuperSense-Tanksensor nach [adahmen/supersense-homeassistant](https://github.com/adahmen/supersense-homeassistant) (MIT, eigene Umsetzung), Truma LevelControl nach [HAOS-Truma-Levelcontrol-Integration](https://github.com/cyclemat/HAOS-Truma-Levelcontrol-Integration) (GPL-3.0), Senso4s nach [senso4s_ble](https://github.com/ksanislo/senso4s_ble) (Apache-2.0) |
| `firmware/tanklevel` | Mopeka-Dekodierung nach [mopeka-iot-ble](https://github.com/Bluetooth-Devices/mopeka-iot-ble), SuperSense-Tanksensor nach [adahmen/supersense-homeassistant](https://github.com/adahmen/supersense-homeassistant) (beide MIT, eigene Umsetzung) |
| `firmware/level` | basiert auf dem Levelsensor von [klehnst](https://github.com/klehnst/ESP32-Adrafruit-BNO085-HomeAssistant-Caravan-Levelsensor-MQTT) (MIT) |
| `firmware/display` | Schriften Montserrat und Font Awesome Free (OFL), Truma-Fehlertexte (eigene Formulierung), microlink (MIT) mit wireguard-lwip (BSD-3-Clause) für Tailscale |
| `firmware/omg` | OpenMQTTGateway (GPL-3.0), wird beim Bauen heruntergeladen |

