<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo/vannode-logo-dark.svg">
    <img src="docs/logo/vannode-logo.svg" alt="VanNode" width="420">
  </picture>
</p>

<p align="center">
  <a href="https://hflocki.github.io/vannode/"><img src="https://img.shields.io/badge/%F0%9F%93%96_Doku_%26_Anleitungen-4DA3F0?style=for-the-badge" alt="📖 Doku & Anleitungen" height="40"></a>
  &nbsp;
  <a href="https://hflocki.github.io/vannode/flasher.html"><img src="https://img.shields.io/badge/%E2%9A%A1_Web--Flasher-46B97C?style=for-the-badge" alt="⚡ Web-Flasher" height="40"></a>
  &nbsp;
  <a href="https://github.com/hflocki/vannode/releases"><img src="https://img.shields.io/badge/%E2%AC%87_Downloads-2F3A45?style=for-the-badge" alt="⬇ Downloads" height="40"></a>
</p>

# VanNode

Elektronik für den Camper, die über **MQTT** zusammenspielt: Tanks, Temperaturen, Batterien, Heizung, Dachlüfter, Dachhaube, Ausrichtung und zwei Displays. Jeder Node ist ein ESP8266/ESP32 mit eigener **Arduino**-Firmware, eigener Web-Oberfläche und Home-Assistant-Discovery. Die Nodes und Displays reden direkt über den Broker miteinander, z. B. den MQTT-Broker des LTE-Routers. Home Assistant kann mitlesen, muss aber nicht laufen.

> **Nutzung auf eigene Gefahr.** VanNode ist ein unentgeltliches Hobbyprojekt ohne Gewähr und ohne Haftung und keine Sicherheitseinrichtung. Lies den [Haftungsausschluss](#haftungsausschluss--nutzung-auf-eigene-gefahr), bevor du etwas nachbaust oder einbaust.

**📖 Doku, Anleitungen und Web-Flasher: [hflocki.github.io/vannode](https://hflocki.github.io/vannode/)** · [Erster Node](docs/start.md) · [Alle Nodes](#nodes) · [Häufige Fragen](docs/fragen.md)

## Warum?

Angefangen hat alles mit Home Assistant und ESPHome. Für den Camper wurde mir das mit der Zeit zu viel: ein Server, der immer laufen muss, damit irgendetwas angezeigt wird, eine YAML-Konfiguration pro Gerät, Updates, die nebenbei etwas verändern, und viele Teile, die alle zusammenpassen müssen. Ein Fahrzeug ist oft tagelang ohne Netz und nur mit Batterie unterwegs, da wollte ich etwas Einfacheres und Robusteres.

Die Grundidee gibt es seit 2023. Lange lief alles nur bei mir im Camper, lokal und nicht öffentlich, und es ist Stück für Stück gewachsen: Jeder Node war ein eigenes kleines Projekt mit eigener Firmware – Tanks, Temperaturen, Heizung, Dachlüfter, Display. Ab Mitte 2026 habe ich alles nach und nach in ein gemeinsames Projekt zusammengezogen, mit gleicher Web-Oberfläche, gleichem MQTT-Schema und gleichen Updates. Daraus ist **VanNode** geworden, in dem jetzt alles vereint läuft.

Deshalb gilt hier:

- **Jeder Node funktioniert für sich allein** – mit eigener Web-Oberfläche zum Einstellen und Anschauen, auch ohne Display und ohne Server.
- **MQTT ist die einzige Verbindung.** Der Broker läuft meist ohnehin auf dem Router. Hat der Router keinen, kann das [Display selbst der Broker sein](firmware/display/README.md#eigener-broker-notfall). Displays lesen direkt vom Broker.
- **Home Assistant ist eine Option, keine Voraussetzung.** Discovery ist eingebaut, wer HA nutzt, bekommt alle Nodes automatisch.
- **Updates über den Browser**, mit Prüfung der Datei und Rückfall auf die alte Firmware, wenn etwas schiefgeht.
- **Web-Oberfläche auf Deutsch, andere Sprachen per [Sprachdatei](docs/betrieb.md#sprache)** – einfach dazu hochladen, ohne neue Firmware.

Das ist keine Kritik an ESPHome oder Home Assistant – beide sind großartig. Für dieses eine Fahrzeug passte ein schlankerer Aufbau einfach besser.

<p align="center"><img src="docs/bilder/vannode-camper.svg" alt="VanNode im Camper: das Display in der Mitte, die Nodes drumherum, alle über MQTT verbunden" width="900"></p>

## Nodes

<!-- devices:start -->

### Displays

| Node | Aufgabe | Hardware | Status | Basis-Topic |
| --- | --- | --- | --- | --- |
| [Display-Node](firmware/display/README.md) | 4″- oder 7″-Wandpanel und Webseite | Guition ESP32-4848S040 (4″) oder ESP32-8048S070C (7″) | im Test | `camper/display` |
| [Pocket-Node](firmware/pocket/README.md) | kleines mobiles Display (M5Stack Core2) | M5Stack Core2 | stabil | `camper/pocket` |

### Sensoren und Steuerung

| Node | Aufgabe | Hardware | Status | Basis-Topic |
| --- | --- | --- | --- | --- |
| [Tanklevel-Node](firmware/tanklevel/README.md) | Frischwasser, Grauwasser und Gas | ESP32-C3 Super Mini (oder klassischer ESP32) | stabil | `camper/tanklevel` |
| [Temp-Node](firmware/temp/README.md) | bis zu 8 Temperaturfühler mit Alarm-Grenzwerten | ESP32-C3 Super Mini + DS18B20 | stabil | `camper/temp` |
| [MaxxFan-Node](firmware/maxxfan/README.md) | Dachlüfter über das VanTurtle-Board | ESP32-C3 + VanTurtle-Board | stabil | `camper/maxxfan` |
| [Level-Node](firmware/level/README.md) | Neigung und Keilhöhe für jedes Rad | ESP32 (S3, C3 oder klassisch) + BNO085 oder MPU-6050 | stabil | `camper/level` |
| [IO-Node](firmware/io/README.md) | Relais, Eingänge und Messwerte frei belegt | ESP32-C3 Super Mini | im Test | `camper/io` |
| [BLE-Node](firmware/ble/README.md) | Bluetooth-Geräte im Camper als Plugins | ESP32-S3 (empfohlen) oder ESP32-C3 | im Test | `camper/ble` |
| [Battery-Node](firmware/battery/README.md) | Batterien per Bluetooth | M5Stack AtomS3 Lite, ESP32, ESP32-C3 oder ESP32-S3 | im Test | `camper/battery` |
| [Powerstation-Node](firmware/powerstation/README.md) | Powerstation per Bluetooth, ohne Cloud | ESP32-S3 | im Test | `camper/powerstation` |
| [Heater-Node](firmware/heater/README.md) | Truma-Heizung und -Klimaanlage am LIN-Bus | ESP32 (DevKit, S3 oder C3) + LIN-Transceiver | im Test | `camper/heater` |
| [Alde-Node](firmware/alde/README.md) | Alde-Heizung auslesen und steuern | ESP32 (DevKit, S3 oder C3) + LIN-Transceiver | experimentell | `camper/alde` |
| [iNetX-Node](firmware/inetx/README.md) | Heizung am Truma-iNet-X-Panel per Bluetooth anzeigen | ESP32 (DevKit oder S3), keine Verkabelung | experimentell | `camper/inetx` |
| [CAN-Node](firmware/can/README.md) | Fahrzeugdaten vom Karosserie-CAN-Bus mitlesen | ESP32-C3 Super Mini, ESP32-S3 oder ESP32 DevKit + CAN-Modul SN65HVD230 (3,3 V) | experimentell | `camper/can` |
| [OMG-Node](firmware/omg/README.md) | Bluetooth-Thermometer über OpenMQTTGateway | ESP32 DevKit oder ESP32-C3 | experimentell | `camper/OMG` |

<!-- devices:end -->

Nicht in diesem Repo: **Router-Daten (GPS, Mobilfunk)** sendet der RUT956 selbst per MQTT, siehe [Router-Daten im Display-README](firmware/display/doku/quellen.md#router-daten-rut956).

Jeder Node hat seine eigene Seite mit Hardware, Einrichtung und Bedienung – im Ordner des Nodes oder auf der [Website](https://hflocki.github.io/vannode/geraete/). Wie die Web-Oberflächen aussehen, zeigen die [klickbaren Mockups](https://hflocki.github.io/vannode/mockups/index.html).

## Loslegen

1. **[Erster Node](docs/start.md)** – Schritt für Schritt, ohne Vorwissen
2. **[Flashen](docs/flasher.md)** – einmal per USB, am einfachsten mit dem [Web-Flasher](https://hflocki.github.io/vannode/flasher.html) im Browser
3. **[Einrichten](docs/einrichten.md)** – Setup-WLAN, WLAN und Broker, Passwörter ab Werk

## Doku

Die ganze Doku gibt es auch als Website: **[hflocki.github.io/vannode](https://hflocki.github.io/vannode/)**.

| Du willst … | Seite |
| --- | --- |
| einen Node kennenlernen, anschließen und bedienen | `firmware/<node>/README.md` (Tabellen oben) |
| wissen, was alle Nodes gemeinsam haben: Update, Rückfall, Sicherung, Ereignisse, Ersatz-Broker, Sprache, Home Assistant | [Betrieb](docs/betrieb.md) |
| selbst kompilieren, mit eigenen Passwörtern in `config_local.h` | [Selbst bauen](docs/ARDUINO.md) |
| ein Topic nachschlagen | [MQTT-Topics](docs/TOPICS.md) |
| einen neuen Node bauen, ein Release machen, Mockups erzeugen | [Entwickeln](docs/entwickeln.md) |
| eine schnelle Antwort | [Häufige Fragen](docs/fragen.md) |

## Hilfe und Austausch

Fragen zu Aufbau, Einrichtung und Betrieb: **[Telegram-Gruppe](https://t.me/+8d_u9IbIokQ1NjFi)**. Fehler und Wünsche bitte als [Issue](https://github.com/hflocki/vannode/issues), damit sie nicht untergehen. In der Gruppe und in Issues keine Passwörter oder Tokens posten.

## Geplant – bei Bedarf melden

Diese Erweiterungen sind vorgesehen, aber noch nicht umgesetzt. Ob und wann sie kommen, ist offen. Wer eins der Geräte hat und es braucht (und beim Testen hilft), meldet sich bitte über ein [Issue](https://github.com/hflocki/vannode/issues).

| Node | Erweiterung |
| --- | --- |
| inetx-node | Heizung am **Truma-iNet-X-Panel** auch **schalten**, sobald das Anzeigen an echten Panels bestätigt ist |
| alde-node | ältere **Alde 3010 / 3020** mit dem alten Bedienteil direkt am Bus; dafür ist zuerst ein Mitschnitt vom Bus nötig |
| tanklevel-node | Gasflaschen mit **Senso4s** und **Truma LevelControl** als Gasquelle, damit Display und Pocket-Node sie wie DIMES und SuperSense zeigen (im ble-node lassen sie sich schon lesen) |
| ble-node | Dieselheizungen **Vevor / Hcalory** und Kompressor-Kühlbox **Alpicool** (anzeigen und steuern) |
| ble-node | Thermometer **SwitchBot** |
| ble-node | **OBD2**: weitere Fahrzeuge, zum Beispiel Iveco Daily (frühestens 2027) |
| ble-node | Sendeintervall der **SuperSense**-Sensoren über die Box einstellen |
| battery-node | Batterien **Eco-Worthy**, **ANT-BMS**, **Vatrer**, **Super B**, **Renogy**; Ladebooster/Batteriecomputer **Votronic** per Bluetooth; **Victron Smart Lithium** und **Smart BatteryProtect** |
| powerstation-node | weitere Powerstations: **Bluetti**, **Anker SOLIX**, **Allpowers** |
| display-node | größeres Display mit **ESP32-P4** (Guition JC1060P470) |
| display-node | Regeln mit den Bedingungen „Fahrt“ und „Router“; Haube des MaxxFan im Abfahrtscheck |
| neuer tpms-node | Reifendrucksensoren **Tiremoni** auf 433 MHz; das Funkprotokoll ist noch nicht entschlüsselt |

**Tester gesucht:** Der neue [inetx-node](firmware/inetx/README.md) verbindet sich per Bluetooth mit einem **Truma-iNet-X-Panel** und zeigt die Werte der Truma Combi oder Alde an, ohne zu schalten. An einem echten Panel getestet ist das noch nicht. Nötig ist nur ein ESP32, keine Verkabelung.

**Tester gesucht:** Der neue [can-node](firmware/can/README.md) liest Kilometerstand, Tank, Zündung und Türen vom CAN-Bus eines **Ducato, Jumper oder Boxer ab 2014**. Er hört nur zu. An einem Fahrzeug getestet ist er noch nicht. Nötig sind ein ESP32 und ein CAN-Modul SN65HVD230.

## Danke

Mein Dank geht an **mot flash** für das Testen und die Anregung, die BLE-Plugins für die Dachhaube RV Tech, den Kühlschrank WCS und die Wasserpumpe CaraWater zu bauen, und für die Vorlagen zu den Anschlussplänen des Alde-Node.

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
Ective, JBD, JK-BMS, LiTime, Redodo, Victron, EcoFlow, Senso4s, Govee, Ruuvi, Mopeka, MaxxFan, Heki, Votronic, Xiaomi, M5Stack, Espressif, Guition, SMLIGHT,
Teltonika und Home Assistant – sind Marken oder eingetragene Marken ihrer Inhaber. Sie stehen hier
nur, um passende Geräte zu benennen. VanNode hat keine Verbindung zu diesen Inhabern und wird von
ihnen weder unterstützt noch geprüft oder empfohlen. Die Protokolle stammen aus öffentlichen
Open-Source-Projekten oder wurden nur ermittelt, damit die Geräte zusammenarbeiten
(Interoperabilität).

## Lizenz

VanNode steht unter der **GNU General Public License Version 3** ([`LICENSE`](LICENSE)) mit
zusätzlichen Bedingungen nach Abschnitt 7 ([`NOTICE.md`](NOTICE.md)):

- der Urhebervermerk „Copyright © 2026 hflocki“, der Link zum Projekt und die Lizenzangaben, die die
  Geräte anzeigen (Seite „Über VanNode“ auf allen Geräte-Webseiten, Wandpanel), bleiben
  in allen Kopien und veränderten Fassungen erhalten;
- veränderte Fassungen müssen als solche gekennzeichnet sein und dürfen nicht als eigenes Werk
  ausgegeben werden;
- Name und Logo „VanNode“ sind nicht Teil der Lizenz: Forks brauchen einen eigenen Namen und ein
  eigenes Logo ([`NAME-UND-LOGO.md`](NAME-UND-LOGO.md)).

Verkaufen erlaubt die GPL, wenn der vollständige Quellcode und diese Hinweise mitgegeben werden.

Fremde Teile behalten ihre Lizenz. Die vollständige Liste, nach Node sortiert, steht nur zentral in der [`NOTICE.md`](NOTICE.md); die Geräte verlinken auf der Seite „Über VanNode“ dorthin. Kurzüberblick:

| Ordner | Fremde Teile |
| --- | --- |
| `firmware/heater` | Protokoll-Logik aus [esphome-truma_inetbox](https://github.com/skrebber/esphome-truma_inetbox) und Timer aus [esphome-truma](https://github.com/havanti/esphome-truma) (GPL-3.0), Test-Mitschnitte aus [WomoLIN](https://github.com/muccc/WomoLIN) (GPL-3.0) |
| `firmware/alde` | LIN-Dekodierung aus [alde-3020he-lin](https://github.com/Mellowgroup-dk/alde-3020he-lin) (Code MIT, Dokumentation CC BY 4.0), Protokoll des Bedienteil-Busses aus [alde_3030_plus](https://github.com/daviddootson/alde_3030_plus) (MIT), Prüfsummen-Erkennung nach [esphome-alde-3020](https://github.com/holdestmade/esphome-alde-3020) (MIT) |
| `firmware/inetx` | Protokollbeschreibung des iNet-X-Panels nach [Truma-INET-X-HA](https://github.com/darenshaw/Truma-INET-X-HA) und [node-red-contrib-truma-inetx](https://www.npmjs.com/package/node-red-contrib-truma-inetx) (eigene Umsetzung, kein Code übernommen) |
| `firmware/can` | Bedeutung der CAN-Daten nach [x290-body-can](https://github.com/rene-o/x290-body-can) von rene-o (Signalliste CC BY 4.0, eigene Umsetzung) |
| `firmware/battery` | Batterie-Protokolle (Daly, Ective, BM2, JBD, JK-BMS, LiTime) und Test-Mitschnitte aus [aiobmsble](https://github.com/patman15/aiobmsble) (Apache-2.0), Victron Instant Readout nach [victron-ble](https://github.com/keshavdv/victron-ble) (Unlicense) |
| `firmware/powerstation` | Protokoll, Wertestrukturen, Befehle und Schlüsseltabelle nach [ha-ef-ble](https://github.com/rabits/ha-ef-ble) (Apache-2.0), Schlüsseltausch nach [ESP32-Ecoflow-BLE](https://github.com/lollokara/ESP32-Ecoflow-BLE) (GPL-3.0), lokales Binden nach [ecoflow-bluetooth](https://github.com/arselzer/ecoflow-bluetooth) (MIT) |
| `firmware/ble` | Dachhauben-Protokoll aus [rvtech-hacs](https://github.com/C64Axel/rvtech-hacs) (MIT), Pumpen-Protokoll nach [toms2k84/Blackforest-Vanlife-SmartCamper](https://github.com/toms2k84/Blackforest-Vanlife-SmartCamper) (MIT) und [geierwally1978/carawater-isp15-ble](https://github.com/geierwally1978/carawater-isp15-ble) (eigene Umsetzung, kein Code übernommen), SuperSense-Tanksensor nach [adahmen/supersense-homeassistant](https://github.com/adahmen/supersense-homeassistant) (MIT, eigene Umsetzung), Truma LevelControl nach [HAOS-Truma-Levelcontrol-Integration](https://github.com/cyclemat/HAOS-Truma-Levelcontrol-Integration) (GPL-3.0), Senso4s nach [senso4s_ble](https://github.com/ksanislo/senso4s_ble) (Apache-2.0) |
| `firmware/tanklevel` | Mopeka-Dekodierung nach [mopeka-iot-ble](https://github.com/Bluetooth-Devices/mopeka-iot-ble), SuperSense-Tanksensor nach [adahmen/supersense-homeassistant](https://github.com/adahmen/supersense-homeassistant) (beide MIT, eigene Umsetzung), Tanksensoren Simarine STR1/2/3 nach der [Beschreibung des Herstellers](https://github.com/Simarine/strx-ble-broadcast-protocol) (MIT, eigene Umsetzung) |
| `firmware/level` | basiert auf dem Levelsensor von [klehnst](https://github.com/klehnst/ESP32-Adrafruit-BNO085-HomeAssistant-Caravan-Levelsensor-MQTT) (MIT) |
| `firmware/display` | Schriften Montserrat und Font Awesome Free (OFL), Truma-Fehlertexte (eigene Formulierung) |
| `firmware/omg` | OpenMQTTGateway (GPL-3.0), wird beim Bauen heruntergeladen |

