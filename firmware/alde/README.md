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

> ⚠️ **IN ENTWICKLUNG** – an einer **Compact 3020** bestätigt: Lesen und Steuern über den Bedienteil-Bus (Sollwert, Gas, Warmwasser aus/an/Boost). Die Werte, die die Heizung selbst auf dem Heizbus sendet (Glykol, Warmwasser, Gebläse, Batterie), sind dort ab 0.15.4 lesbar und mit dem Servicemenü verglichen, ebenso der Heizstab mit 1, 2 und 3 kW. Grundlage: Mitlesen aus [alde-3020he-lin](https://github.com/Mellowgroup-dk/alde-3020he-lin), Steuerung aus [alde_3030_plus](https://github.com/daviddootson/alde_3030_plus).

Liest die Werte einer **Alde Compact 3020 HE, 3030 oder 3030 Plus** (Warmwasser-Heizung) und stellt sie per **MQTT** bereit – für das Display, die Pocket-Node und optional Home Assistant. Optional steuert er die Heizung auch.

Der Node arbeitet an **zwei getrennten Bussen**, beide sind einzeln abschaltbar. **Zum Steuern reicht ein Transceiver am Bedienteil-Bus**, der Heizbus bringt nur zusätzliche Messwerte:

| Bus | Anschluss | Rolle des ESP | Wozu |
|---|---|---|---|
| **Heizbus** (9600 Baud) | Buchse „Control panel“ an der Heizung, per Splitter | hört nur zu, UART **ohne TX-Pin** (Ausnahme: der [Versuch mit dem Licht](#versuch-licht-der-klimaanlage-schalten)) | Glykol, Warmwasser, Heizstab-Leistung, Gebläse, Batterie, Landstrom … |
| **Bedienteil-Bus** (CI-Bus, 19200 Baud, optional) | Anschluss für ein externes Bedienteil am Alde-Bedienteil | **LIN-Master**: fragt ab, sendet nur bei „Lesen und steuern“ Befehle | Sollwert, Außentemperatur, Gas, Heizstab-Stufe, Warmwasser, Pumpe, Störung – **und Steuerung** |

| Ausbau | Werte | Steuern |
|---|---|---|
| Nur Bedienteil-Bus (1 Transceiver) | Raum, außen, Sollwert, Gas, Heizstab-Stufe, Warmwasser-Modus, Pumpe, 230 V, Störung | ja |
| Nur Heizbus (1 Transceiver) | Raum, Glykol, Warmwasser-Temperatur, Batterie, Landstrom, Heizstab in W, Gebläse, Klimaanlage | nein |
| Beide (2 Transceiver) | alles | ja |

Der Heizbus ist bisher nur an der Compact 3020 HE dekodiert; an der 3030 kann er andere oder keine Werte liefern.

Auf dem Heizbus ist das Bedienteil Master, dort steuert der Node nichts (Hintergrund: [CONTROL-NOT-SOLVED.md](https://github.com/Mellowgroup-dk/alde-3020he-lin/blob/main/docs/CONTROL-NOT-SOLVED.md)). Am externen Anschluss ist das Bedienteil dagegen Slave und nimmt Befehle an – so wie von einem Fremd-Bedienteil. Der Bedienteil-Bus ist ab Werk **aus**.

**Ohne Verkabelung:** Hängt die Alde an einem **Truma-iNet-X-Panel**, kann sich der Node stattdessen per **Bluetooth** mit dem Panel verbinden (Anschluss „BLE (Truma iNet X)“, siehe [unten](#anschluss-ble-truma-inet-x-experimentell)) – experimentell, noch nicht im Fahrzeug getestet.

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

| Teil | Hinweis |
|---|---|
| ESP32 | siehe Tabelle unten; der Chip bestimmt, ob beide Busse gleichzeitig gehen |
| LIN-Modul, z. B. TJA1020 / TJA1021 | je Bus eins |
| Pegelwandler 3,3 V ↔ 5 V (z. B. BSS138, 4 Kanäle) | **bei den meisten fertigen LIN-Modulen nötig**, siehe *Verdrahtung* |
| RJ12-Splitter (nur Heizbus) | an der Buchse **„Control panel“** der Heizung, das Original-Bedienteil bleibt dran |
| Step-down 12 V → 5 V | versorgt den ESP aus dem Bordnetz (5V-Pin) |

### Welcher ESP

| Chip | Heizbus und Bedienteil-Bus | Release-Datei | Hinweis |
|---|---|---|---|
| **ESP32 DevKit (WROOM-32)** – Empfehlung | beide gleichzeitig | ✓ `alde-node-esp32` | Standard-Pins passen, kein eigenes Kompilieren nötig |
| ESP32-S3 | beide gleichzeitig | ✓ `alde-node-esp32s3` | GPIO 25 gibt es nicht, GPIO 26–37 je nach Modul für Flash/PSRAM belegt |
| ESP32-C3 | nur **einer** von beiden (ein freier UART) | – selbst kompilieren | für die Steuerung den Heizbus ausschalten (Web-UI → Alde → Heizbus) |

### Anschlüsse am Alde-Bedienteil

Das Bedienteil hat zwei RJ12-Buchsen (6-polig). Gezählt wird **mit Blick in die Buchse**, Rastnase unten:

```
 Gelbe Buchse – Bedienteil-Bus (Steuerung, 19200 Baud)
 ┌───────────────────────┐
 │  6   5   4   3   2   1 │
 └───────────┬───────────┘
             └── Pin 4: LIN (in Ruhe ca. 10,5 V)  → LIN-Modul „Bedienteil“
 Alle anderen Pins unbelegt – nichts anschließen.

 Rote Buchse – Heizbus (nur mithören, 9600 Baud)
 ┌───────────────────────┐
 │  6   5   4   3   2   1 │
 └───────┬───┬───────┬───┘
         │   │       └── Pin 2: Masse  → GND
         │   └────────── Pin 4: LIN    → LIN-Modul „Heizbus“ (nur RX)
         └────────────── Pin 5: 12 V   → 12 V LIN-Module / Step-down
```

Die rote Buchse ist belegt (Kabel zur Heizung) – dort mit einem RJ12-Splitter (1 auf 2) abgreifen.

**Gesamtaufbau** (beide Busse, ESP32-S3):

```
 rote Buchse ──Splitter──┬── Heizung (bleibt dran)
                         └── Pin 4 LIN ─► LIN-Modul A (Heizbus) ── RX ─► Pegelwandler ─► GPIO16
                             Pin 5 12V ─► LIN-Module 12V + Step-down 12→5 V ─► ESP 5V
                             Pin 2 GND ─► gemeinsame Masse (Module, Wandler, ESP)

 gelbe Buchse ── Pin 4 LIN ─► LIN-Modul B (Bedienteil, Master-Widerstand an)
                               RX ◄─► Pegelwandler ◄─► GPIO4
                               TX ◄── Pegelwandler ◄── GPIO5
                               SLP ◄─ Pegelwandler ◄── GPIO6
```

Nur steuern? Dann reicht Modul B; nur mitlesen (3020 HE)? Dann reicht Modul A.

### Verdrahtung

**Pegelwandler ja oder nein?** Der TJA1020-Chip selbst kommt mit 3,3 V aus, aber die meisten fertigen LIN-Module haben einen eigenen 5-V-Regler und ziehen **RX auf 5 V** hoch – das verträgt der ESP32 nicht auf Dauer. Prüfen: Modul an 12 V, ESP nicht angeschlossen, RX gegen GND messen.

| Messung an RX | Lösung |
|---|---|
| ca. 5 V | Pegelwandler (einfachste Lösung, alle Leitungen darüber) oder nur an RX einen Spannungsteiler (10 kΩ vom Modul, 20 kΩ nach GND) |
| höchstens 3,3 V | direkt anschließen |

TX und SLP (ESP → Modul) brauchen eigentlich keinen Wandler, der TJA1020 schaltet ab ca. 2 V. Sie über denselben Wandler zu führen, schadet aber nicht; ein BSS138-Wandler schafft 19200 Baud problemlos.

**Pins je ESP** (GPIO-Nummern):

| Leitung | ESP32 DevKit | ESP32-S3 | ESP32-C3 |
|---|---|---|---|
| 5 V (vom Step-down) | VIN / 5V | 5V (5V0) | 5V |
| 3,3 V | 3V3 | 3V3 | 3V3 |
| Bedienteil-Bus RX | 26 | 4 | 4 |
| Bedienteil-Bus TX | 25 | 5 | 5 |
| Bedienteil-Bus SLP | – (SLP fest an HV) | 6 | 6 |
| Heizbus RX | 16 | 16 | 3 (nur ohne Bedienteil-Bus) |
| Heizbus TX (nur für den [Versuch](#versuch-licht-der-klimaanlage-schalten), ab Werk nicht belegt) | z. B. 17 | z. B. 17 | z. B. 10 |
| Heizbus SLP | – (SLP fest an HV) | – (SLP fest an HV) | – (SLP fest an HV) |

**Pegelwandler** (4 Kanäle; LV-Seite = ESP mit 3,3 V, HV-Seite = LIN-Modul mit 5 V):

| Pegelwandler | ESP-Seite (LV) | Modul-Seite (HV) |
|---|---|---|
| LV / HV | ESP 3V3 | ESP 5V |
| GND | ESP GND | LIN-Modul GND |
| Kanal 1 | Bedienteil-Bus RX | LIN-Modul (Bedienteil) RX |
| Kanal 2 | Bedienteil-Bus TX | LIN-Modul (Bedienteil) TX |
| Kanal 3 | Bedienteil-Bus SLP (S3, C3) | LIN-Modul (Bedienteil) SLP |
| Kanal 4 | Heizbus RX | LIN-Modul (Heizbus) RX |

Nur Bedienteil-Bus (ein LIN-Modul): Kanal 4 bleibt frei. Am ESP32 DevKit bleibt Kanal 3 frei und SLP des Moduls kommt direkt an HV. INH am Modul bleibt frei.

| Weitere Leitungen | Nach |
|---|---|
| 12 V: Bordnetz **oder** rote RJ12-Buchse Pin 5 (per Splitter) | LIN-Modul 12V, über den Step-down 12 V → 5 V auch ESP 5V |
| Masse: Bordnetz **oder** rote RJ12-Buchse Pin 2 (per Splitter) | LIN-Modul GND, ESP GND |
| gelbe RJ12-Buchse: **nur Pin 4 LIN** | LIN-Modul (Bedienteil) LIN |
| rote RJ12-Buchse per Splitter: Pin 4 LIN | LIN-Modul (Heizbus) LIN |

> ⚠️ **An der gelben Buchse gibt es weder 12 V noch Masse.** Dort nur Pin 4 (LIN) anschließen, alle anderen Pins bleiben frei. 12 V und Masse kommen aus dem Bordnetz oder von der roten Buchse (Pin 5 = 12 V, Pin 2 = Masse). Wer Versorgung an der gelben Buchse sucht, bekommt keine Spannung – oder legt sie im schlimmsten Fall verpolt an.
>
> **Vor dem Anschließen nachmessen** (Heizung an): Je nach Blickrichtung (auf die Buchse oder auf den Stecker) ist die Zählung gespiegelt, aus Pin 2 wird Pin 5 und umgekehrt. 12 V gegen Masse messen, bevor der Wandler drankommt; viele kleine Step-down-Module haben keinen Verpolungsschutz.

Der 5V-Pin führt nur 5 V, wenn der ESP über USB oder einen Step-down versorgt wird.

**`config_local.h` je ESP** (nur beim Selbst-Kompilieren; mit den Release-Dateien für ESP32 DevKit und ESP32-S3 nicht nötig – dort den Heizbus im Web-UI ausschalten, wenn nur der Bedienteil-Bus angeschlossen ist):

| ESP | Einträge |
|---|---|
| ESP32 DevKit | keine (Standard-Pins); nur Bedienteil-Bus: `DEFAULT_LIN_ENABLED false` |
| ESP32-S3 | keine (Standard-Pins); nur Bedienteil-Bus: `DEFAULT_LIN_ENABLED false` |
| ESP32-C3 | `DEFAULT_LIN_ENABLED false` (für die Steuerung) |

Beispiel, nur Bedienteil-Bus:

```cpp
#define DEFAULT_LIN_ENABLED  false   // only the panel bus transceiver is fitted
```

Andere Pins stellst du auf der Webseite unter *Alde → Pins* ein (Heizbus RX/TX/SLP, Bedienteil-Bus RX/TX/SLP; das Gerät startet danach neu), etwa die Belegung RX 16 / TX 17 / SLP 25 an einem ESP32 DevKit – dann aber den Heizbus-RX von 16 weg legen. `LIN_RX_PIN`, `LIN_TX_PIN`, `CI_RX_PIN`, `CI_TX_PIN`, `LIN_SLP_PIN`, `CI_SLP_PIN` in `config_local.h` ändern nur den Standard.

Allgemein:

- **12 V** an das LIN-Modul, **Masse** gemeinsam mit Heizung/Bedienteil und ESP – beides aus dem Bordnetz oder von der roten Buchse, nie von der gelben.
- **SLP/NSLP** auf High legen oder an einen GPIO (`*_SLP_PIN`), sonst ist der Transceiver aus.
- **Heizbus:** nur RX anschließen, TX bleibt frei (außer für den [Versuch mit dem Licht](#versuch-licht-der-klimaanlage-schalten)). **Kein Master-Widerstand** – Master ist das Alde-Bedienteil. Das Bedienteil muss angeschlossen bleiben, ohne es ist auf dem Bus Ruhe. LIN, Masse und 12 V kommen über das RJ12-Kabel der roten Buchse.
- **Bedienteil-Bus:** RX und TX anschließen. Hier ist der ESP Master, also **Master-Widerstand 1 kΩ mit Diode von 12 V auf LIN** (bei vielen TJA1020-Modulen eine Lötbrücke oder ein Jumper).

Bedienteil-Bus: An der 3030 Plus ist das die **gelbe RJ12-Buchse** (nur Pin 4 LIN, in Ruhe etwa 10,5 V; die übrigen Pins sind unbelegt), der Heizbus liegt dort an der roten Buchse (Pin 4 LIN, Pin 5 12 V, Pin 2 Masse). Im Service-Menü muss nichts freigeschaltet werden: Die Option „Remote Control“ unter *System Configuration* kann aus bleiben. Ist sie an, meldet das Bedienteil eventuell „Remote control missing“ – das ist nur kosmetisch.

**3030:** Von einem Nutzer bestätigt: ESP mit **einem** LIN-Modul an der gelben Buchse, ESP als Master, läuft seit Tagen stabil. Das Alde-Bedienteil bleibt angeschlossen und lässt sich weiter ganz normal bedienen. Angemeldet wird dort mit Funktions-ID **3** (also Heizung „3030 Plus“). Ein anderes Projekt hat an einer Compact 3030 ohne Plus auch ID **2** erfolgreich getestet (Lesen und alle Befehle).

> ⚠️ **Pumpe:** Laut demselben Test stellt jeder Steuerbefehl über diesen Bus den Pumpenmodus am Bedienteil von „Dauer“ auf „Auto“ zurück. Wer die Pumpe für eine zweite Wärmequelle (z. B. Dieselheizung über den Alde-Kreislauf) auf „Dauer“ braucht, sollte in dieser Zeit nicht über den Node steuern (auch keinen Zeitplan laufen lassen), sondern nur lesen.

**Compact 3020:** Bei einem Tester bestätigt (Funktions-ID 1): Sollwert, Gas aus/an und Warmwasser aus/an/Boost werden vom Bedienteil übernommen. Das Bedienteil antwortet dort etwa auf jede vierte Abfrage nicht; der Node fragt dann nach und wiederholt Befehle, bis sie bestätigt sind. Möglicherweise unterstützen ältere 3020-Bedienteile den Bus noch nicht. **Wer es an einer anderen 3020 ausprobiert, bitte melden** – mit Baujahr und Software-Version des Bedienteils.

## Einrichten

Allgemein (Setup-WLAN, WLAN, MQTT, Login): [Einrichten](../../docs/einrichten.md). Für dieses Gerät:

### Bedienteil-Bus einschalten

Web-UI → **Alde → Bedienteil-Bus (Steuerung)**:

| Modus | Was passiert |
|---|---|
| Aus (Werkseinstellung) | Der zweite UART ist aus, auf dem Anschluss passiert nichts |
| Nur lesen | Der ESP meldet sich einmal an (`0x3C`, Hersteller `0x41DE`, Funktions-ID der Heizung) und fragt jede Sekunde den Info-Frame `0x1B` ab. Er sendet keine Befehle |
| Lesen und steuern | zusätzlich Befehle per Control-Frame `0x1A`. Vor jedem Befehl wird der Stand neu gelesen, danach fünfmal schnell nachgefragt, damit die Bestätigung gleich da ist. Jeder Befehl steht im Ereignis-Log |
| Nur mithören (Diagnose) | Der ESP sendet **gar nichts** (TX-Pin vom UART getrennt und auf High), er sammelt nur, welche Frames andere Geräte schicken: je LIN-ID Kopfzeilen, Antworten, Länge, Prüfsumme (LIN 1/2) und die letzten Daten. Anzeige im Reiter **Debug**, abrufbar unter `/api/sniff`, neue IDs im Ereignis-Log. Keine Werte per MQTT |

Dazu die **Heizung** wählen (Funktions-ID: Compact 3020 = 1, 3030 = 2, 3030 Plus = 3; auch der Modellname in Home Assistant). An einer 3030 funktioniert nachweislich „3030 Plus“ (ID 3) – bei einer 3030 also am besten damit anfangen und die **Heizstab-Höchststufe** (0–3 kW, Werkseinstellung 1 kW; Home Assistant und Web-UI bieten nur die erlaubten Stufen an).

Ist nur der Bedienteil-Bus verdrahtet: **Alde → Heizbus** ausschalten. Das Gerät startet neu, die Heizbus-Werte verschwinden aus Web-UI und Home Assistant, und am C3 wird der UART für den Bedienteil-Bus frei.

#### Web-Seite: Reiter

| Reiter | Inhalt |
|---|---|
| Live | Werte, Heizung steuern (bei „Lesen und steuern“) |
| Alde | Anschluss (LIN-Bus / BLE Truma iNet X, Koppeln), Heizbus und Bedienteil-Bus: Modus, Heizung, Heizstab-Höchststufe |
| Verbindung | WLAN, MQTT-Broker, Access Point |
| Einstellungen | Schalter **Debug**, Status, Web-Login, Firmware- & Web-Update, Sicherung, Ereignisse, Neustart, Über VanNode |
| Debug | nur mit Debug oder im Modus „Nur mithören“: Bus-Statistik, Heizbus-Frames mit Versuchswerten für die 3030, Mithör-Tabelle, Log-Fenster |

**Debug** (Reiter Einstellungen) schreibt zusätzlich jede Signaländerung am Heizbus und die Frames am Bedienteil-Bus ins Log (dasselbe wie der serielle Befehl `sig`). Das Log liegt im RAM (16 kB, älteste Zeilen fallen raus) und ist nach einem Neustart leer. **Herunterladen** speichert es als `.log`-Datei, vorne mit Firmware-Version, Einstellungen (ohne WLAN-, MQTT- und Zugangsdaten) und Bus-Statistik – so bitte an die Entwicklung schicken. **Zustand ins Log** schreibt alle aktuellen Werte dazu (wie der serielle Befehl `read`).

**Heizbus – Frames** (Reiter Debug, `/api/linframes`) zeigt je LIN-ID den letzten Frame; Bytes, die sich seit dem Zurücksetzen geändert haben, sind gelb. So lassen sich Heizungen entschlüsseln, deren Heizbus noch nicht dekodiert ist (z. B. Compact 3030): zurücksetzen, am Bedienteil genau eine Sache ändern, schauen, was gelb wird. Darunter stehen **Versuchswerte für die 3030** (mögliche Glykol-/Warmwassertemperatur aus ID 0x15, Pumpe aus 0x03/0x13) – unbestätigt, nur dort angezeigt, nicht per MQTT.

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

1. **Leitung legen:** TX des LIN-Moduls am Heizbus (rote Buchse) mit einem freien GPIO verbinden, z. B. 17. Kein Master-Widerstand.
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

#### Wer ist Master auf dem Bedienteil-Bus? (Mithören)

Auf der gelben Buchse ist der ESP der Master, das Bedienteil antwortet nur – so beschreibt es alde_3030_plus, und an einer 3030 ist es in der Praxis bestätigt (Bedienteil bleibt bedienbar). Bei einer Heizung, an der das nicht klappt, klärt der Modus **„Nur mithören (Diagnose)“**:

4. **iNet-Box abstecken**, ESP an die gelbe Buchse, Modus „Nur mithören“, ein paar Minuten laufen lassen und das Bedienteil normal bedienen.
   - Liste bleibt leer, „völlige Ruhe auf dem Bus“ → das Bedienteil wartet auf einen Master: „Nur lesen“ / „Lesen und steuern“ passen.
   - Es erscheinen Kopfzeilen → das Bedienteil ist auf dieser Buchse selbst Master. Dann bitte melden – der Node bräuchte einen Slave-Modus.
5. Wer eine **iNet-Box** hat: dasselbe mit angeschlossener iNet-Box (ESP parallel über einen Splitter). Die Liste zeigt dann, welche IDs die beiden austauschen. Den Master-Widerstand am ESP-Modul dafür möglichst abklemmen, die iNet-Box bringt ihren eigenen mit.

Ergebnis bitte als Bildschirmfoto der Tabelle schicken, mit Heizungsmodell sowie Baujahr und Software-Version des Bedienteils.

Erst „Nur lesen“ ausprobieren: Kommen plausible Werte (Sollwert und Raum wie am Bedienteil), dann erst steuern – und dabei an der Heizung bleiben.

## MQTT

Basis-Topic `camper/alde`: Werte vom Heizbus (Raum, Glykol, Warmwasser, Gas, Heizstab …), mit Bedienteil-Bus zusätzlich Sollwert, Außentemperatur und Status, Befehle unter `…/cmd/…` (nur im Modus „Lesen und steuern“). Alle Topics mit Quelle (LIN-Frame und Byte): **[docs/TOPICS.md](../../docs/TOPICS.md#alde-heizung-camperalde)**.

**Gemeinsame Heizungs-Topics:** Die wichtigsten Werte gehen zusätzlich unter `camper/heater/control_status/…` raus, in derselben Form wie beim heater-node, Befehle nimmt der Node auch unter `camper/heater/set/…` an ([Liste](../../docs/TOPICS.md#gemeinsame-heizungs-topics)). Regeln und Anzeigen müssen so nicht wissen, welche Heizung eingebaut ist. Basis-Topic im Reiter *Alde* (leer = aus). Läuft im selben Netz ein heater-node oder inetx-node, das Feld leeren: Nur einer darf die Heizung melden.

Unbekannte Werte werden verworfen (sie werden nie zu „aus“). Home Assistant bekommt für die Steuerung eine Zahl (Sollwert), zwei Schalter (Heizung an/aus, Gas) und zwei Auswahlen (Heizstab, Warmwasser); sie verschwinden wieder, wenn die Steuerung ausgeschaltet wird. Alle Werte retained.

## Fehlersuche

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
| Board | ESP32 DevKit (Release-Datei `alde-node-esp32`) oder ESP32-S3 (`alde-node-esp32s3`, Board *ESP32S3 Dev Module*, USB CDC On Boot an); ESP32-C3 geht auch (siehe *Welcher ESP*) |
| Zusätzliche Bibliotheken | NimBLE-Arduino 2.5.1 (h2zero), auch wenn nur LIN genutzt wird |
| Web-Oberfläche | einmalig über das Upload-Formular (`http://<ip>/` → `data/index.html.gz`) |

## Technik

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
