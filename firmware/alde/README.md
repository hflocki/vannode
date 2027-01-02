# Alde-Node – Alde-Heizung auslesen und steuern

> **Achtung:** Ohne Gewähr, Nutzung auf eigene Gefahr – siehe [Haftungsausschluss](../../README.md#haftungsausschluss--nutzung-auf-eigene-gefahr).

<!-- vannode-doc: device -->

| | |
| --- | --- |
| **Hardware** | ESP32 (DevKit, S3 oder C3) + LIN-Transceiver |
| **Status** | experimentell |
| **Basis-Topic** | `camper/alde` |
| **Setup-WLAN** | `Alde-Node-XXXXXX` (Passwort: [Einrichten](../../docs/einrichten.md#setup-wlan-und-passwörter-ab-werk)) |
| **Mockup** | [Web-Oberfläche ansehen](https://hflocki.github.io/vannode/mockups/alde.html) |
| **Versionen** | [CHANGELOG](CHANGELOG.md) |

Liest die Werte einer **Alde Compact 3020 HE, 3030 oder 3030 Plus** (Warmwasser-Heizung), stellt sie per **MQTT** bereit und steuert die Heizung auf Wunsch auch: für das Display, die Pocket-Node und optional Home Assistant. Das Alde-Bedienteil bleibt dran und funktioniert weiter.

**So gehst du vor:**

1. [Nachsehen, ob deine Heizung passt](#passt-deine-heizung). Dafür brauchst du noch nichts.
2. [Ausbau wählen und Teile besorgen](#teile).
3. [Firmware aufspielen](#schritt-1-am-tisch-vorbereiten) und am Tisch einrichten, noch ohne Heizung.
4. [Verdrahten](#anschlusspläne) und [nachmessen](#messen-bevor-die-heizung-dran-kommt).
5. [Erst nur lesen](#schritt-2-erst-nur-lesen). Dabei kann der Node an der Heizung nichts verstellen.
6. [Steuern freigeben](#schritt-3-steuern-freigeben).

Bis zum Verdrahten kann an der Heizung nichts passieren. Passt danach ein Messwert nicht oder bist du unsicher, hör auf und frag erst nach.

Teil des Verbunds [VanNode](../../README.md): eigene **Web-Oberfläche**, Home-Assistant-Discovery, Updates ohne USB.

## Funktionen

- 17 Werte vom Bus plus „Klimaanlage aktiv“ und „LIN-Bus“ unter `camper/alde/<key>`, Home Assistant legt die Entitäten automatisch an (Gas, Klimaanlage aktiv und LIN-Bus als Binärsensoren)
- Werte gehen bei Änderung raus, höchstens alle *Sendeabstand* Sekunden (Standard 5 s), unverändert spätestens jede Minute
- Ungültige Werte (Platzhalter `0xFFFF`/`0x7FFF`, unbekannte Gas-Codes, falsche Prüfsumme) werden verworfen, der letzte gültige Wert bleibt stehen
- Bedienteil-Bus erkennt die Prüfsumme des Bedienteils selbst (erweitert oder klassisch, wie in [esphome-alde-3020](https://github.com/holdestmade/esphome-alde-3020)) und sendet Befehle mit derselben
- Optional Bedienteil-Bus: 11 weitere Werte und – nur im Modus „Lesen und steuern“ – Heizung an/aus, Sollwert (5–30 °C), Gas, Heizstab (bis zur eingestellten Höchststufe) und Warmwasser (aus/an/Boost) per MQTT, Web-UI und Home Assistant
- Vor jedem Befehl meldet sich der Node neu am Bedienteil an und liest den aktuellen Stand. Gesendet wird nur, was sich wirklich ändert; am Bedienteil gemachte Einstellungen werden nicht überschrieben
- **Schutz vor einem zweiten Master:** Vor dem ersten Senden und nach einem Verbindungsverlust hört der Node 1,5 s nur zu. Kommt dabei etwas auf den Bus, hängt schon ein anderer LIN-Master dran (z. B. Truma CP Plus oder ein zweiter Controller) – dann sendet der Node nichts und prüft alle 10 s erneut (Ereignis-Log, Reiter Debug)
- Kein Befehl, solange das Bedienteil „beschäftigt“ oder eine Störung meldet: Ist es beschäftigt, wartet der Node bis zu 40 s (nach jeder Änderung sind es rund 30 s). Bei einer Störung versucht er es bis zu fünfmal im Abstand von 0,3 s. Danach verwirft er den Befehl (Ereignis-Log)
- **Am Display bedienen:** Mit der Heizungsquelle *Alde (alde-node)* zeigt und schaltet die Heizungsseite des [Displays](../display/doku/quellen.md#heizung-über-den-alde-node) die Alde (ab Display 2.51.0).
- **Heizstab-Höchststufe** (Werkseinstellung 1 kW): Höhere Stufen lehnt der Node ab, damit eine schwache Landstrom-Absicherung nicht auslöst. Am Bedienteil selbst bleibt alles einstellbar
- **Zeitplan** (Wochentage, bis zu 3 Schaltzeiten pro Tag, je Heizung an/aus, Sollwert und Warmwasser): läuft im Node selbst, auch ohne Display; braucht „Lesen und steuern“ und die Uhrzeit (NTP über Router/Internet oder Karte *Uhrzeit*). Ein/aus und Plan auch per MQTT ([Topics](../../docs/TOPICS.md#alde-heizung-camperalde))
- Unbekannter Warmwasser-Modus (Bitwert 3) wird nicht gemeldet statt als „an“
- Web-Oberfläche: Live-Werte, Bus-Zustand, Steuerung, Einstellungen, MQTT, WLAN, Login (ab Werk `admin` / `admin`)
- Setup-WLAN `Alde-Node-XXXXXX` (192.168.4.1) beim ersten Start und wenn das WLAN 60 s fehlt
- Firmware (`.bin`) und Web-Oberfläche (`index.html.gz`) im Web-UI hochladbar, dazu Arduino-OTA

## Hardware

### Passt deine Heizung?

Nimm das Bedienteil ab und sieh dir die Rückseite an:

| Heizung und Bedienteil | Lesen | Steuern |
|---|---|---|
| **Compact 3020 HE**, Bedienteil mit gelber und roter Buchse | ja | ja |
| **Compact 3030 / 3030 Plus**, Bedienteil mit gelber und roter Buchse | ja, über die gelbe Buchse | ja |
| 3020 mit älterem Bedienteil (schwarze Buchsen) | nicht erprobt | nein |
| Compact 3010 | nicht erprobt | nein |
| Alde an einem **Truma-iNet-X-Panel** | per Bluetooth, [ohne Verkabelung](#anschluss-ble-truma-inet-x-experimentell) | per Bluetooth |

An der gelben Buchse darf nichts anderes hängen, zum Beispiel ein Truma CP Plus oder ein zweiter Controller. Auf diesem Anschluss darf es nur einen Master geben.

### Was geprüft ist und was nicht

| Punkt | Stand |
|---|---|
| Lesen und Steuern an der 3020 HE (Sollwert, Gas, Warmwasser aus/an/Boost) | an einer Heizung bestätigt |
| Messwerte vom Heizbus der 3020 HE (Glykol, Warmwasser, Gebläse, Batterie, Heizstab 1, 2 und 3 kW) | an einer Heizung mit dem Servicemenü verglichen |
| Lesen und Steuern an der 3030 | von einem Nutzer bestätigt, mit einem LIN-Modul an der gelben Buchse |
| Heizbus an der 3030 | noch nicht entschlüsselt, liefert andere oder keine Werte |
| Klimaanlage am Heizbus | An/Aus und Lüfterstufe an einer 3020 mit Aventa aufgezeichnet, die übrigen Werte sind unbestätigt |
| [Licht der Klimaanlage schalten](#versuch-licht-der-klimaanlage-schalten) | Versuch, in einem VanNode-Aufbau noch nicht erprobt |
| [Anschluss per Bluetooth](#anschluss-ble-truma-inet-x-experimentell) (Truma iNet X) | noch nicht im Fahrzeug erprobt |

Wer es an einer anderen Heizung ausprobiert, meldet sich bitte, mit Heizungsmodell sowie Baujahr und Software-Version des Bedienteils.

### Sicherheit

- Vor dem Anschließen **stromlos machen**: 12 V und 230 V am Fahrzeug aus.
- **Nie 12 V an den ESP oder den Pegelwandler.** Beide gehen sofort kaputt.
- An der **gelben Buchse nur Pin 4** anschließen. Dort gibt es weder 12 V noch Masse.
- Die Plusleitung bekommt eine eigene **Sicherung mit 1 A**, nah an der Abnahmestelle.
- Der Node schickt nur Befehle, die es auch am Bedienteil gibt, und greift nicht in den Kessel ein. Es bleibt trotzdem eine Gasheizung: Bleib bei den ersten Befehlen dabei.

### Teile

Drei Ausbaustufen, jede baut auf der vorherigen auf. **Zum Steuern reicht Plan 1**, der Heizbus bringt nur zusätzliche Messwerte:

| Plan | Was du bekommst |
|---|---|
| **1 – nur steuern** | Raum, Außentemperatur, Sollwert, Gas, Heizstab-Stufe, Warmwasser-Modus, Pumpe, Störung, 230 V (nicht an der 3020) und die Steuerung |
| **2 – mit Heizbus** (3020 HE) | dazu Glykol, Warmwasser-Temperatur, Platine, Batterie, Brennergebläse, Heizstab in Watt, Landstrom, Klimaanlage |
| **3 – mit Licht der Klimaanlage** (3020 HE) | dazu der [Versuch](#versuch-licht-der-klimaanlage-schalten), das Licht der Klimaanlage zu schalten |

| Teil | Plan 1 | Plan 2 | Plan 3 | Worauf achten |
|---|---|---|---|---|
| ESP32-S3 oder ESP32 DevKit (WROOM-32) | 1 | 1 | 1 | für beide gibt es fertige Firmware. Ein C3 kann nur einen der beiden Busse und muss selbst kompiliert werden |
| LIN-Modul mit TJA1020 oder TJA1021 | 1 | 2 | 2 | mit Anschlüssen für 12V, LIN, GND, RX, TX und SLP |
| Pegelwandler 3,3 V ↔ 5 V, 4 Kanäle (z. B. BSS138) | 1 | 1 | 2 | die meisten LIN-Module geben an RX 5 V aus, das verträgt der ESP nicht. Am ESP32 DevKit reicht auch für Plan 3 einer |
| Wandler 12 V auf 5 V | 1 | 1 | 1 | bei Modulen mit Stellschraube erst 5 V einstellen und messen, dann den ESP anschließen |
| Sicherungshalter mit 1 A | 1 | 1 | 1 | |
| RJ12-Stecker oder -Kabel, 6-polig | 1 | 1 | 1 | für die gelbe Buchse |
| RJ12-Splitter, 1 auf 2 | – | 1 | 1 | 6-polig, alle Adern durchverbunden |

**Nicht nötig:** eine iNet Box oder ein zweites Bedienteil. Der Wandler auf 5 V verträgt das Bordnetz direkt, die LIN-Module auch. Ein zweiter Wandler, der die 12 V glättet, schadet nicht, muss aber nicht sein.

### Die Buchsen am Bedienteil

Das Bedienteil hat zwei RJ12-Buchsen (6-polig). Gezählt wird **mit Blick in die Buchse**, Rastnase unten:

```
 Gelbe Buchse – Bedienteil-Bus (Steuerung)
 ┌───────────────────────┐
 │  6   5   4   3   2   1 │
 └───────────┬───────────┘
             └── Pin 4: LIN (in Ruhe ca. 10,5 V)  → LIN-Modul 1
 Alle anderen Pins unbelegt – nichts anschließen.

 Rote Buchse – Heizbus (Kabel zur Heizung)
 ┌───────────────────────┐
 │  6   5   4   3   2   1 │
 └───────┬───┬───────┬───┘
         │   │       └── Pin 2: Masse
         │   └────────── Pin 4: LIN    → LIN-Modul 2
         └────────────── Pin 5: 12 V
```

Die rote Buchse ist belegt. Dort kommt der Splitter dazwischen, das Kabel zur Heizung bleibt dran. Dieselbe Leitung liegt auch an der Buchse „Control panel“ der Heizung.

> ⚠️ **Nachmessen, nicht auf Farben verlassen:** Je nachdem, ob du auf die Buchse oder auf den Stecker schaust, ist die Zählung gespiegelt. Aus Pin 2 wird dann Pin 5 und umgekehrt.

### Anschlusspläne

Gezeichnet für den **ESP32-S3**. Für den ESP32 DevKit gelten andere Pins, sie stehen in der Kabelliste darunter. Du musst die Pläne nicht auf Anhieb verstehen, in der Liste kommt jedes Kabel einzeln dran.

**Plan 1 – nur steuern**

![Plan 1: gelbe Buchse, ein LIN-Modul, Pegelwandler und ESP32-S3](../../docs/bilder/alde/plan-1-steuern.svg)

**Plan 2 – steuern und Heizbus mitlesen**

![Plan 2: wie Plan 1, dazu ein zweites LIN-Modul mit Splitter an der roten Buchse](../../docs/bilder/alde/plan-2-heizbus.svg)

**Plan 3 – dazu der Versuch mit dem Licht der Klimaanlage**

![Plan 3: wie Plan 2, dazu TX des zweiten LIN-Moduls über einen zweiten Pegelwandler](../../docs/bilder/alde/plan-3-licht.svg)

### Kabel für Kabel

Alles stromlos: Sicherung raus, USB ab, nichts am Bedienteil. Hake jede Zeile erst ab, wenn du sie noch einmal nachgesehen hast. Die Nummern stehen auch in den Plänen.

| Nr. | Von | Nach | Plan | ☐ |
|---|---|---|---|---|
| 1 | Bordnetz Plus, **über die Sicherung** | LIN-Module 12V, Wandler IN+ | 1, 2, 3 | ☐ |
| 2 | Bordnetz Minus | LIN-Module GND, Wandler IN− | 1, 2, 3 | ☐ |
| 3 | Wandler OUT+ (5 V) | ESP 5V, Pegelwandler HV | 1, 2, 3 | ☐ |
| 4 | Wandler OUT− | ESP GND, Pegelwandler GND | 1, 2, 3 | ☐ |
| 5 | ESP 3V3 | Pegelwandler LV | 1, 2, 3 | ☐ |
| 6 | gelbe Buchse, nur Pin 4 | LIN-Modul 1 LIN | 1, 2, 3 | ☐ |
| 7 | LIN-Modul 1 RX → HV1 | LV1 → ESP *Bedienteil-Bus RX* | 1, 2, 3 | ☐ |
| 8 | LIN-Modul 1 SLP → HV2 | LV2 → ESP *Bedienteil-Bus SLP*. **ESP32 DevKit:** SLP direkt an 5 V | 1, 2, 3 | ☐ |
| 9 | LIN-Modul 1 TX → HV3 | LV3 → ESP *Bedienteil-Bus TX* | 1, 2, 3 | ☐ |
| 10 | Splitter an der roten Buchse, Pin 4 | LIN-Modul 2 LIN | 2, 3 | ☐ |
| 11 | LIN-Modul 2 RX → HV4 | LV4 → ESP *Heizbus RX* | 2, 3 | ☐ |
| 12 | LIN-Modul 2 SLP | 5 V | 2, 3 | ☐ |
| 13 | LIN-Modul 2 TX → Pegelwandler 2 HV1 | LV1 → ESP *Heizbus TX*. **ESP32 DevKit:** über den freien Kanal 2 des ersten Pegelwandlers | 3 | ☐ |

Der zweite Pegelwandler in Plan 3 braucht ebenfalls 5 V an HV, 3,3 V an LV und Masse. INH an den LIN-Modulen bleibt frei, in Plan 2 auch TX am LIN-Modul 2. Die Kanäle der Pegelwandler sind alle gleich, du kannst sie tauschen, solange HV und LV desselben Kanals zusammengehören.

**Pins am ESP** (ab Werk):

| Leitung | ESP32-S3 | ESP32 DevKit | ESP32-C3 |
|---|---|---|---|
| Bedienteil-Bus RX | 4 | 26 | 4 |
| Bedienteil-Bus TX | 5 | 25 | 5 |
| Bedienteil-Bus SLP | 6 | – (SLP an 5 V) | 6 |
| Heizbus RX | 16 | 16 | 3 (nur ohne Bedienteil-Bus) |
| Heizbus TX (nur Plan 3, ab Werk nicht eingetragen) | z. B. 17 | z. B. 17 | – |
| 5 V vom Wandler | 5V (5V0) | VIN / 5V | 5V |

Andere Pins stellst du auf der Webseite unter *Alde → Pins* ein, das Gerät startet danach neu. Am S3 sind GPIO 26 bis 37 je nach Modul durch den Speicher belegt.

### Master-Widerstand

Am **Bedienteil-Bus (LIN-Modul 1)** ist der ESP der Master. Der LIN-Standard sieht dort **1 kΩ mit Diode nach 12 V** vor. Viele Module haben dafür eine Lötbrücke oder einen Jumper, bei manchen ist er schon fest bestückt. Ohne ihn kann es bei kurzem Kabel trotzdem laufen. Antwortet das Bedienteil nicht oder gibt es Aussetzer, sieh hier zuerst nach.

Am **Heizbus (LIN-Modul 2)** gehört keiner hin, dort ist das Alde-Bedienteil der Master.

### Messen, bevor die Heizung dran kommt

Die Kabel zum Bedienteil (Nr. 6 und 10) sind noch nicht eingesteckt. Zuerst nur den **Wandler allein** an 12 V: Am Ausgang müssen etwa 5 V anliegen. Dann alles verbinden, Sicherung einsetzen und messen, schwarze Messspitze an Masse:

| Messpunkt | Das muss herauskommen |
|---|---|
| 12V an jedem LIN-Modul | Bordspannung, etwa 12 bis 14 V |
| Pegelwandler HV | etwa 5 V |
| Pegelwandler LV | etwa 3,3 V |
| LV1 bis LV4 | etwa 3,3 V, **niemals 5 V** |

Stimmt ein Wert nicht, sofort die Sicherung ziehen und die Kabelliste noch einmal durchgehen.

Dann bei eingeschaltetem Bedienteil am Stecker für die gelbe Buchse messen, noch ohne ihn ans LIN-Modul anzuschließen: **Pin 4 gegen Masse etwa 10,5 V.** Die anderen Pins führen nichts. Passt das, alles wieder stromlos machen und Nr. 6 und 10 anschließen.

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Für dieses Gerät:

### Schritt 1: Am Tisch vorbereiten

Der ESP hängt nur am USB-Kabel, noch nicht an der Heizung.

1. Firmware aufspielen: [Web-Flasher](../../docs/flasher.md).
2. WLAN und MQTT eintragen: [Einrichten](../../docs/einrichten.md).
3. Im Reiter *Alde* die **Heizung** wählen. An einer 3030 zuerst „3030 Plus“ nehmen, das ist dort bestätigt.
4. Nur bei **Plan 1**: *Alde → Heizbus* ausschalten. Das Gerät startet neu.

### Schritt 2: Erst nur lesen

1. Alles wie oben verdrahtet und gemessen, 12 V am Fahrzeug an, Sicherung einsetzen.
2. *Alde → Bedienteil-Bus (Steuerung)* auf **Nur lesen** stellen. Am Alde-Bedienteil musst du nichts freischalten.
3. Im Reiter *Live* vergleichen: Raumtemperatur und Sollwert müssen mit dem Bedienteil übereinstimmen.
4. Am Bedienteil den Sollwert ändern. Nach wenigen Sekunden muss der neue Wert im Reiter *Live* stehen.
5. Eine Weile so laufen lassen, am besten einen Tag.

Stimmt etwas nicht, erst die [Fehlersuche](#fehlersuche), noch nicht steuern.

### Schritt 3: Steuern freigeben

> ⚠️ **Pumpe:** An einer 3030 stellte jeder Steuerbefehl den Pumpenmodus am Bedienteil von „Dauer“ auf „Auto“ zurück. Wer die Pumpe für eine zweite Wärmequelle auf „Dauer“ braucht (z. B. Dieselheizung über den Alde-Kreislauf), sollte in dieser Zeit nur lesen und auch keinen Zeitplan laufen lassen.

1. Den Bedienteil-Bus auf **Lesen und steuern** stellen.
2. *Heizstab höchstens* passend zur Absicherung am Landstrom wählen (ab Werk 1 kW). Höhere Stufen lehnt der Node ab.
3. Den Sollwert um ein halbes Grad ändern. Das Bedienteil muss den neuen Wert zeigen.
4. Danach einzeln Warmwasser, Gas und Heizstab testen und jedes Mal am Bedienteil nachsehen. Zwischen zwei Änderungen können rund 30 s vergehen, so lange nimmt das Bedienteil nichts Neues an.

| Modus | Was passiert |
|---|---|
| Aus (Werkseinstellung) | Auf dem Anschluss passiert nichts |
| Nur lesen | Der Node meldet sich an und fragt jede Sekunde den Stand ab. Er sendet keine Befehle |
| Lesen und steuern | zusätzlich Befehle. Vor jedem wird der Stand neu gelesen, danach schnell nachgefragt, damit die Bestätigung gleich da ist. Jeder Befehl steht im Ereignis-Log |
| Nur mithören (Diagnose) | Der Node sendet gar nichts und sammelt nur, was andere Geräte schicken, siehe [Mithören](#wer-ist-master-auf-dem-bedienteil-bus-mithören) |

### Anschluss BLE (Truma iNet X, experimentell)

Für Fahrzeuge, in denen die Alde von einem **Truma-iNet-X-Panel** bedient wird: Der Node verbindet sich per Bluetooth mit dem Panel – so wie die Truma-App – und braucht **keinen LIN-Transceiver und keine Verkabelung** außer der Stromversorgung. Der ESP muss nur in Funkreichweite des Panels sein.

**Umschalten:** Web-UI → **Alde → Anschluss** → „BLE (Truma iNet X)“ → Speichern. Das Gerät startet neu; die LIN-Busse werden dann gar nicht geöffnet. Zurück geht es genauso mit „LIN-Bus“.

**Koppeln (einmalig):**

1. Am Panel (oder in der Truma-App) **„Gerät hinzufügen“** öffnen.
2. Im Reiter **Alde** auf **Koppeln** drücken. Für 3 Minuten darf der Node sich koppeln („Just Works“, ohne PIN), danach verbindet er sich nach jedem Neustart von selbst.
3. Das Panel speichert nur wenige Kopplungen (etwa 4). Ist es voll, dort eine alte löschen. **Kopplung löschen** im Web-UI entfernt nur die Seite des ESP – am Panel dann ebenfalls löschen.

**Was der Node dabei macht:** verbinden, anmelden (das Panel vergibt eine Bus-Adresse), die Themen der Heizung abonnieren, sich als „VanNode Alde“ ausweisen und alle Geräte am Panel nach ihren Werten fragen. Danach meldet das Panel jede Änderung von selbst; alle 45 s fragt der Node etwas Kleines nach, damit die Verbindung als lebendig gilt. Die Uhr des Panels wird nicht gestellt (der Node kennt keine Uhrzeit).

| Wert / Befehl | Am Panel-Bus |
|---|---|
| Sollwert | `AirHeating.TgtTemp` der Alde (Zehntelgrad) – der Wert, auf den die Alde regelt |
| Raum, Außen | `AirHeating.Temp`, `AirHeating.ExtTemp` |
| Gas, Heizstab-Stufe | `EnergySrc.GasLevel`, `EnergySrc.ElectricLevel` (0–3 kW, begrenzt durch „Heizstab höchstens“) |
| Warmwasser aus / an / Boost | `WaterHeating.Active`, `WaterHeating.BoostMode` |
| Heizung an / aus | `RoomClimate.Mode` des Panels (3 = Heizen, 0 = aus) |
| Störung | `ErrorReset.ErrCode` der Alde (Liste nicht leer) |

Es gehen dieselben MQTT-Topics und Home-Assistant-Entitäten raus wie beim Bedienteil-Bus im Modus „Lesen und steuern“; nur Umwälzpumpe und 230 V gibt es hier nicht. Gesendet wird nur, was sich vom gemeldeten Stand unterscheidet, und immer an das Gerät, das den Wert meldet.

Das Panel wechselt seine Bluetooth-Adresse regelmäßig, der ESP erkennt es am Schlüssel aus der Kopplung wieder. Er selbst benutzt eine feste Adresse (ab 0.21.0, danach einmal neu koppeln). Klappt das Wiederverbinden nach einem Abbruch nicht, das Panel aus- und einschalten; zum Testen `#define INETX_PRIVACY 1` in `config_local.h` setzen (private Adresse) und neu koppeln.

Den Stand der Verbindung zeigen der Reiter **Alde** und der Reiter **Debug** (Zustand, Kopplung, Nachrichten, Bus-Adressen). Mit **Debug** an steht jede Nachricht als Hex im Log – bei Problemen bitte das Log herunterladen und schicken.

Grundlage ist die Beschreibung des Protokolls im Home-Assistant-Projekt [Truma-INET-X-HA](https://github.com/darenshaw/Truma-INET-X-HA) (GPL-3.0); die Umsetzung hier ist eigener Code (`inetx_proto.*`, `inetx.*`, Host-Test `tests/inetx_test.cpp`), gemeinsam mit dem [inetx-node](../inetx/README.md).

### Versuch: Licht der Klimaanlage schalten

> ⚠️ **Nur zum Testen, ab Werk aus.** Der Node sendet dabei auf dem Heizbus, über den das Bedienteil auch die Heizung steuert. Behalte die Heizung beim ersten Versuch im Blick. In einem VanNode-Aufbau ist das noch nicht erprobt.

Über den Bedienteil-Bus lässt sich das Licht einer Truma Aventa nur ausschalten. Auf dem Heizbus fragt das Alde-Bedienteil aber regelmäßig nach einer **Truma iNet Box**. Antwortet der Node an ihrer Stelle, nimmt das Bedienteil Befehle an, auch für das Licht. Beschrieben und an einer Compact 3020 HE mit Aventa getestet ist das im Projekt [womo-esp-public](https://github.com/Fiver235/womo-esp-public).

**Voraussetzungen:** Compact 3020 mit Klimaanlage am Heizbus und **keine echte iNet Box** am Bus.

1. **Leitung legen** wie in [Plan 3](#anschlusspläne): TX des LIN-Moduls am Heizbus über den Pegelwandler an einen freien GPIO, z. B. 17. Kein Master-Widerstand.
2. *Alde → Pins → Heizbus TX* eintragen und speichern.
3. *Einstellungen → Debug* einschalten.
4. Im Reiter *Debug* den Schalter **Als iNet Box antworten** einschalten. Das Gerät startet neu.
5. Warten, bis dort *angemeldet* steht. Das kann ein paar Minuten dauern, dann werden die Knöpfe *Licht an* und *Licht aus* frei.

| Zustand | Bedeutung |
|---|---|
| hört zu, ob der Platz frei ist | normal nach dem Start; der Node sendet erst, wenn das Bedienteil mehrmals gefragt und niemand geantwortet hat |
| bereit, Bedienteil fragt noch nicht ab | der Node antwortet, das Bedienteil hat ihn noch nicht übernommen |
| angemeldet, warte auf den Stand | das Bedienteil hat noch nicht gemeldet, was eingestellt ist |
| echte iNet Box am Bus, sende nichts | eine iNet Box antwortet selbst |
| TX-Leitung kommt nicht an, sende nicht | der Node hört sich selbst nicht: Leitung, Pin oder SLP des Moduls prüfen |
| Störung beim Senden, Pause | ein anderes Gerät hat gleichzeitig gesendet; nach einer Minute hört der Node neu zu |

Ein Lichtbefehl enthält immer den ganzen Stand, den das Bedienteil zuletzt gemeldet hat, geändert wird nur das Licht. Passt dieser Stand nicht zum Bedienteil-Bus, wartet der Node und verwirft den Befehl nach 20 s.

**Per MQTT:** `camper/alde/cmd/light` mit `1` oder `0` ([Topics](../../docs/TOPICS.md#alde-heizung-camperalde)). Werte von `2` bis `100` (Prozent) nimmt der Node erst an, wenn er die Helligkeit im Stand des Bedienteils erkannt hat. Dafür einmal am Bedienteil dimmen, z. B. auf 60 %. Ob das Bedienteil die Helligkeit dort überhaupt meldet, ist offen.

**Beenden:** Schalter oder Debug ausschalten, der Node hört dann wieder nur zu. Verhält sich das Bedienteil danach ungewöhnlich, die Heizung kurz stromlos machen.

## Bedienung

### Web-Oberfläche

| Reiter | Inhalt |
|---|---|
| Live | Werte, Heizung steuern (bei „Lesen und steuern“) |
| Alde | Anschluss (LIN-Bus / BLE Truma iNet X, Koppeln), Heizbus und Bedienteil-Bus: Modus, Heizung, Heizstab-Höchststufe |
| Verbindung | WLAN, MQTT-Broker, Access Point |
| Einstellungen | Schalter **Debug**, Status, Web-Login, Firmware- & Web-Update, Sicherung, Ereignisse, Neustart, Über VanNode |
| Debug | nur mit Debug oder im Modus „Nur mithören“: Bus-Statistik, Heizbus-Frames mit Versuchswerten für die 3030, Mithör-Tabelle, Log-Fenster |

**Debug** (Reiter Einstellungen) schreibt zusätzlich jede Signaländerung am Heizbus und die Frames am Bedienteil-Bus ins Log (dasselbe wie der serielle Befehl `sig`). Das Log liegt im RAM (16 kB, älteste Zeilen fallen raus) und ist nach einem Neustart leer. **Herunterladen** speichert es als `.log`-Datei, vorne mit Firmware-Version, Einstellungen (ohne WLAN-, MQTT- und Zugangsdaten) und Bus-Statistik – so bitte an die Entwicklung schicken. **Zustand ins Log** schreibt alle aktuellen Werte dazu (wie der serielle Befehl `read`).

**Heizbus – Frames** (Reiter Debug, `/api/linframes`) zeigt je LIN-ID den letzten Frame; Bytes, die sich seit dem Zurücksetzen geändert haben, sind gelb. So lassen sich Heizungen entschlüsseln, deren Heizbus noch nicht dekodiert ist (z. B. Compact 3030): zurücksetzen, am Bedienteil genau eine Sache ändern, schauen, was gelb wird. Darunter stehen **Versuchswerte für die 3030** (mögliche Glykol-/Warmwassertemperatur aus ID 0x15, Pumpe aus 0x03/0x13) – unbestätigt, nur dort angezeigt, nicht per MQTT.

## MQTT

Basis-Topic `camper/alde`: Werte vom Heizbus (Raum, Glykol, Warmwasser, Gas, Heizstab …), mit Bedienteil-Bus zusätzlich Sollwert, Außentemperatur und Status, Befehle unter `…/cmd/…` (nur im Modus „Lesen und steuern“). Alle Topics mit Quelle (LIN-Frame und Byte): **[docs/TOPICS.md](../../docs/TOPICS.md#alde-heizung-camperalde)**.

**Gemeinsame Heizungs-Topics:** Die wichtigsten Werte gehen zusätzlich unter `camper/heater/control_status/…` raus, in derselben Form wie beim heater-node, Befehle nimmt der Node auch unter `camper/heater/set/…` an ([Liste](../../docs/TOPICS.md#gemeinsame-heizungs-topics)). Regeln und Anzeigen müssen so nicht wissen, welche Heizung eingebaut ist. Basis-Topic im Reiter *Alde* (leer = aus). Läuft im selben Netz ein heater-node oder inetx-node, das Feld leeren: Nur einer darf die Heizung melden.

Unbekannte Werte werden verworfen (sie werden nie zu „aus“). Home Assistant bekommt für die Steuerung eine Zahl (Sollwert), zwei Schalter (Heizung an/aus, Gas) und zwei Auswahlen (Heizstab, Warmwasser); sie verschwinden wieder, wenn die Steuerung ausgeschaltet wird. Alle Werte retained.

## Fehlersuche

| Anzeige oder Problem | Was tun |
|---|---|
| Live: *Bedienteil antwortet nicht* | Steckt der Stecker in der **gelben** Buchse, und ist es wirklich Pin 4 (Zählung gespiegelt)? RX und TX vertauscht? Liegt SLP auf High? Gemeinsame Masse? Dann den [Master-Widerstand](#master-widerstand) prüfen |
| Live: *Kein Verkehr auf dem Heizbus* | Heizbus angeschlossen? Bei Plan 1 den Heizbus ausschalten. Sonst Splitter, Pin 4 und SLP am LIN-Modul 2 prüfen. Das Alde-Bedienteil muss dran sein, ohne es ist auf dem Bus Ruhe |
| Live: *Heizbus aus und Bedienteil-Bus aus* | Im Reiter *Alde* einen der beiden einschalten |
| Werte kommen und gehen | Wackelkontakt an den Steckkabeln, Lötstellen am Pegelwandler, fehlender Master-Widerstand am LIN-Modul 1 |
| *Steuerung ist aus* | Bedienteil-Bus auf *Lesen und steuern* stellen |
| *Bedienteil beschäftigt* | Normal nach einer Änderung, rund 30 s lang. Der Node wartet bis zu 40 s und schickt den Befehl dann |
| *Fremder LIN-Master am Bedienteil-Bus* | An der gelben Buchse hängt noch ein anderes Gerät, z. B. ein Truma CP Plus. Der Node sendet nichts, solange es dran ist |
| Glykol, Warmwasser-Temperatur, Batterie fehlen | Die kommen nur vom Heizbus (Plan 2) und bisher nur an der 3020 HE |
| Heizstab lässt sich nicht höher stellen | *Heizstab höchstens* im Reiter *Alde* anheben, wenn der Landstrom das hergibt |
| Bedienteil meldet „Remote control missing“ | Nur kosmetisch. Die Option „Remote Control“ unter *System Configuration* im Alde-Menü kann aus bleiben |
| Der ESP startet nicht oder geht aus | 5 V am ESP messen. Der 5V-Pin braucht den Wandler oder USB |

Hilft das nicht: *Einstellungen → Debug* einschalten, das Problem nachstellen, im Reiter *Debug* das Log herunterladen und mitschicken.

### Wer ist Master auf dem Bedienteil-Bus? (Mithören)

Auf der gelben Buchse ist der ESP der Master, das Bedienteil antwortet nur – so beschreibt es alde_3030_plus, und an einer 3030 ist es in der Praxis bestätigt (Bedienteil bleibt bedienbar). Bei einer Heizung, an der das nicht klappt, klärt der Modus **„Nur mithören (Diagnose)“**:

1. **iNet-Box abstecken**, ESP an die gelbe Buchse, Modus „Nur mithören“, ein paar Minuten laufen lassen und das Bedienteil normal bedienen.
   - Liste bleibt leer, „völlige Ruhe auf dem Bus“ → das Bedienteil wartet auf einen Master: „Nur lesen“ / „Lesen und steuern“ passen.
   - Es erscheinen Kopfzeilen → das Bedienteil ist auf dieser Buchse selbst Master. Dann bitte melden – der Node bräuchte einen Slave-Modus.
2. Wer eine **iNet-Box** hat: dasselbe mit angeschlossener iNet-Box (ESP parallel über einen Splitter). Die Liste zeigt dann, welche IDs die beiden austauschen. Den Master-Widerstand am ESP-Modul dafür möglichst abklemmen, die iNet-Box bringt ihren eigenen mit.

Ergebnis bitte als Bildschirmfoto der Tabelle schicken, mit Heizungsmodell sowie Baujahr und Software-Version des Bedienteils.

In diesem Modus ist der TX-Pin vom UART getrennt. Gesammelt werden je LIN-ID Kopfzeilen, Antworten, Länge, Prüfsumme (LIN 1/2) und die letzten Daten, abrufbar auch unter `/api/sniff`. Werte per MQTT gibt es dabei keine.

### Serieller Monitor (115200 Baud)

| Befehl | Wirkung |
|---|---|
| `read` | Statistik beider Busse (Heizbus gültig/verworfen/leer, Bedienteil-Bus Abfragen/Befehle und Rohbytes) und alle Werte |
| `measure` | Werte sofort per MQTT senden |
| `sig` | Mitschnitt an/aus: jeder Signal-Frame, dessen Inhalt sich ändert, als Hex (`[SIG] 47 (len=8): …`) – zum Vergleichen mit dem Bedienteil. Reine Messwert-Änderungen (Temperatur, Batterie, Gebläse) stehen nicht drin. `[DIAG]` zeigt Diagnose-Frames, die seit dem Start oder dem Zurücksetzen der Frame-Tabelle neu sind |
| `noauth` | Web-Login auf Werks-Login `admin` / `admin` zurücksetzen |
| `help` | Befehle anzeigen |

## Selbst bauen

Board-Paket, gemeinsame Bibliotheken, Board-Einstellungen, erstes Flashen, LittleFS-Plugin und Hilfe bei Upload-Problemen: **[docs/ARDUINO.md](../../docs/ARDUINO.md)**. Hier nur, was für dieses Gerät gilt.

| Einstellung | Wert |
|---|---|
| Board | ESP32 DevKit (Release-Datei `alde-node-esp32`) oder ESP32-S3 (`alde-node-esp32s3`, Board *ESP32S3 Dev Module*, USB CDC On Boot an); ESP32-C3 geht auch (siehe unten) |
| Zusätzliche Bibliotheken | NimBLE-Arduino 2.5.1 (h2zero), auch wenn nur LIN genutzt wird |
| Web-Oberfläche | einmalig über das Upload-Formular (`http://<ip>/` → `data/index.html.gz`) |

Nur beim Selbst-Kompilieren nötig: `config_local.h`. `LIN_RX_PIN`, `LIN_TX_PIN`, `CI_RX_PIN`, `CI_TX_PIN`, `LIN_SLP_PIN` und `CI_SLP_PIN` ändern den Standard der Pins. Ein ESP32-C3 hat nur einen freien UART und kann deshalb nur einen der beiden Busse. Für die Steuerung schaltest du dort den Heizbus aus:

```cpp
#define DEFAULT_LIN_ENABLED  false   // only the panel bus transceiver is fitted
```

## Technik

### Die beiden Busse

| Bus | Anschluss | Rolle des ESP | Wozu |
|---|---|---|---|
| **Heizbus** (9600 Baud) | rote Buchse am Bedienteil oder Buchse „Control panel“ an der Heizung, per Splitter | hört nur zu, UART **ohne TX-Pin** (Ausnahme: der [Versuch mit dem Licht](#versuch-licht-der-klimaanlage-schalten)) | Messwerte der Heizung |
| **Bedienteil-Bus** (CI-Bus, 19200 Baud) | gelbe Buchse, Anschluss für ein externes Bedienteil | **LIN-Master**: fragt ab, sendet nur bei „Lesen und steuern“ Befehle | Stand des Bedienteils **und Steuerung** |

Auf dem Heizbus ist das Bedienteil Master, dort steuert der Node nichts (Hintergrund: [CONTROL-NOT-SOLVED.md](https://github.com/Mellowgroup-dk/alde-3020he-lin/blob/main/docs/CONTROL-NOT-SOLVED.md)). Am externen Anschluss ist das Bedienteil dagegen Slave und nimmt Befehle an, so wie von einem Fremd-Bedienteil.

**Ablauf am Bedienteil-Bus:** Der Node meldet sich an (`0x3C`, Hersteller `0x41DE`, Funktions-ID der Heizung) und fragt jede Sekunde den Info-Frame `0x1B` ab. Befehle gehen per Control-Frame `0x1A` raus, danach fragt er fünfmal schnell nach. Funktions-IDs: Compact 3020 = 1, 3030 = 2, 3030 Plus = 3. An der 3030 eines Nutzers läuft ID 3, ein anderes Projekt hat an einer 3030 ohne Plus auch ID 2 erfolgreich getestet.

**An der Compact 3020** (ID 1) antwortet das Bedienteil etwa auf jede vierte Abfrage nicht. Der Node fragt dann nach und wiederholt Befehle, bis sie bestätigt sind.

### Pegelwandler

Der TJA1020 selbst kommt mit 3,3 V aus, aber die meisten fertigen LIN-Module haben einen eigenen 5-V-Regler und ziehen **RX auf 5 V** hoch. Wer es genau wissen will, misst am Modul mit 12 V und ohne ESP die Spannung an RX gegen Masse. Bei höchstens 3,3 V geht es ohne Wandler. Bei 5 V reicht an RX auch ein Spannungsteiler (10 kΩ vom Modul, 20 kΩ nach Masse). TX und SLP brauchen eigentlich keinen Wandler, der TJA1020 schaltet ab etwa 2 V. Ein BSS138-Wandler schafft 19200 Baud problemlos.

SLP muss auf High liegen, sonst ist der Transceiver aus.

### 12 V von der roten Buchse

Statt aus dem Bordnetz können 12 V und Masse auch über den Splitter von der roten Buchse kommen (Pin 5 und Pin 2). Nie von der gelben. Vorher messen, viele kleine Wandler haben keinen Verpolungsschutz.

### Tests ohne Heizung

`tests/run.sh` übersetzt die Protokoll-Teile für den PC:

- `alde_test`: künstlicher Heizbus-Zyklus mit den Rohwerten aus der Doku von alde-3020he-lin (Byte für Byte, Platzhalter, falsche Prüfsumme, Warmwasser aus, Klimaanlage wach, Bus-Timeout)
- `ci_test`: Bedienteil-Bus – Anmeldung, Info-Frame mit Echo, das Beispiel-Frame aus der Doku von alde_3030_plus, Befehle ändern nur ihr Feld, Grenzen, Sonderwerte, unveränderte Werte werden nicht gesendet, Sperre bei „beschäftigt“/Störung, Warmwasser-Modus 3
- `box_test`: Versuch mit dem iNet-Bus – sendet erst auf freiem Platz und nie neben einer echten iNet Box, Anmeldung, Lichtbefehl Byte für Byte wie in einer Aufzeichnung, Abbruch ohne Echo und bei Kollision, zu späte Antworten
- `sniff_test`: Mithören – Paritätsbits, gemischter Verkehr (LIN 1 und 2, Kopfzeile ohne Antwort, falsche Prüfsumme), über zwei Lesevorgänge verteilte Frames, Störbytes

Läuft auch in der GitHub Action.

```bash
bash firmware/alde/tests/run.sh
```

## Lizenz

GNU GPL Version 3 mit zusätzlichen Bedingungen (Urhebervermerk bleibt erhalten, veränderte Fassungen sind zu kennzeichnen), siehe [LICENSE](LICENSE) und [NOTICE.md](../../NOTICE.md). Name und Logo „VanNode“ sind nicht Teil der Lizenz: [NAME-UND-LOGO.md](../../NAME-UND-LOGO.md).

Ohne Gewähr, Nutzung auf eigene Gefahr; die Haftung ist ausgeschlossen, soweit gesetzlich zulässig (siehe [NOTICE.md](../../NOTICE.md)). Fremde Teile: Die Heizbus-Dekodierung stammt aus [Mellowgroup-dk/alde-3020he-lin](https://github.com/Mellowgroup-dk/alde-3020he-lin) (Code MIT, siehe [LICENSE-alde-MIT](LICENSE-alde-MIT), Dokumentation CC BY 4.0), das Protokoll des Bedienteil-Busses aus [daviddootson/alde_3030_plus](https://github.com/daviddootson/alde_3030_plus) (MIT, siehe [LICENSE-alde3030-MIT](LICENSE-alde3030-MIT)). Produkt- und Firmennamen sind Marken ihrer Inhaber, VanNode hat keine Verbindung zu ihnen.
