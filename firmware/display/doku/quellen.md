# Display-Node: Weitere Quellen

← [Display-Node](../README.md) · Werte, die nicht von VanNode-Geräten kommen: Zigbee- und Bluetooth-Sensoren, die CampMatic-Heizungsbox und die Daten des Routers.

## Sensoren (Zigbee & Bluetooth)

*Einstellungen → Sensoren & Topics → Sensoren*. Jeder Sensor hat Name, Funk und Typ (Zigbee-Kontakt, Zigbee-Klima, Bluetooth-Klima) und die Adresse.

**Zigbee** (Gateway, das ZCL-Attribute einzeln sendet, Topic `<Basis>/<Adresse>/1/<Cluster>/<Attribut>`, Basis Standard `camper/zigbee/data`). Der SMLIGHT-Hub sendet `{"data":{"val":…,"type_sm":"report","status":"SUCCESS"}}`; Werte mit `"type_sm":"report"` hat der Hub schon umgerechnet (°C, %, kPa) und werden so übernommen. Nur Rohwerte (`report_raw` oder eine nackte Zahl) laufen über die Teiler:

| Cluster/Attribut | Wert | Anzeige |
| --- | --- | --- |
| `0006/0000` | 0 = zu, 1 = offen (mit „umgekehrt“ andersherum) | Kontakt: zu/offen |
| `0001/0021` | % (report) bzw. 0…200 roh | Batterie in % |
| `0402/0000` | °C (report) bzw. roh | roh ÷ 10 (einstellbar; der ZCL-Standard wäre ÷ 100) |
| `0405/0000` | % (report) bzw. roh | roh ÷ 1 (einstellbar) |
| `0403/0000` | kPa (report) bzw. roh in hPa | hPa |
| `0008/0000` | 1…254 | Licht: Helligkeit |

Textwerte wie `"ON"`/`"OFF"` (so meldet z. B. eine LED-Leiste ihren Zustand) gelten als 1/0.

**Schalter / Steckdosen** (Typ *Zigbee · Schalter / Steckdose*): nur An/Aus über `…/cmd/<IEEE>/1/0006`, Zustand aus `0006/0000`. Ebenfalls volle IEEE-Adresse eintragen.

**Lichter / LED-Leisten** (Typ *Zigbee · Licht*): Auf der Seite *Licht* (und überall, wo angehakt) gibt es je Licht eine Karte mit Schalter, Helligkeit und Farbknöpfen (Warmweiß, Kaltweiß, Rot, Orange, Grün, Blau, Lila), auf der Webseite zusätzlich einen freien Farbwähler. Geschaltet wird über die Befehls-Topics des SMLIGHT-Hubs, Basis = Zigbee-Basis ohne `/data` (also `camper/zigbee/cmd/<IEEE>/1/…`). Dafür muss beim Licht die **16-stellige IEEE-Adresse** eingetragen sein (Short-ID reicht hier nicht):

| Aktion | Topic | Payload |
| --- | --- | --- |
| An/Aus | `…/cmd/<IEEE>/1/0006` | `ON` / `OFF` |
| Helligkeit | `…/cmd/<IEEE>/1/0008/0000` | `1`…`254` |
| Farbe | `…/cmd/<IEEE>/1/0300/0007` | `#rrggbb` |
| Farbtemperatur | `…/cmd/<IEEE>/1/0300/000a` | Mired, z. B. `370` warm, `153` kalt |

Die Farbe meldet der Hub nicht zurück; angezeigt wird die zuletzt hier gewählte. **IN ENTWICKLUNG:** Helligkeit und Farbe sind nach der [SMLIGHT-MQTT-API](https://smlight.tech/support/manuals/books/slzb-os/page/mqtt-api) umgesetzt und noch nicht an der Leiste getestet; An/Aus-Rückmeldung ist aus dem Mitschnitt bestätigt.

Die Adresse darf die IEEE-Adresse (`0x00158d…`) oder die Short-ID (`9c68`) sein, mit oder ohne `0x`, Groß-/Kleinschreibung egal. Wer nicht weiß, welche das Gateway ins Topic schreibt, trägt beide ein (*Zweite Adresse*).

**Bluetooth** über [OpenMQTTGateway](../../omg): Topic `<Basis>/<MAC>` (Standard `camper/OMG/BTtoMQTT`), ausgewertet werden `tempc`, `hum`, `pres`, `batt`. Das funktioniert mit allen Thermometern, die OMG entschlüsselt (Govee H5075/H5179, Ruuvi-Tag, Xiaomi LYWSD03MMC, Inkbird …).

- **Gefunden, aber noch nicht eingetragen:** Unten in der Liste stehen Adressen, die gesendet haben, aber unbekannt sind; *+ übernehmen* legt sie an.
- **device.json einlesen:** Liste im Format `{"zigbee_devices":[{"name":"Kueche","shortId":"9c68","ieeeAddr":"0x00158d…","isWeatherSensor":true}],"ble_devices":[{"name":"Govee Wohnen","mac":"A4C138…"}]}` übernimmt alle Geräte auf einmal (danach *Sensoren speichern*).
- **Anzeigen auf:** je Sensor Haken für die Seiten, auf denen er erscheint:
  - **🌡️ Temperatur** (Klima-Sensoren, Standard): Temperaturseite mit Luftfeuchte und Batterie, in der Temperatur-Kachel wählbar, 24-h-Verlauf
  - **💡 Licht** (Lichter, Standard): Seite *Licht* mit einer Karte je Licht, die Home-Kachel *Licht* zeigt, welche an sind
  - **🔌 Schalter** (Typ *Zigbee · Schalter / Steckdose*, Standard; Lichter auf Wunsch): Seite *Schalter* mit An/Aus je Gerät, Home-Kachel *Schalter*
  - **🚪 Sensoren** (Kontakte, Standard; Klima-Sensoren auf Wunsch): Seite *Sensoren* mit allen Fenstern und Türen (offen/zu, Batterie) bzw. Temperatur und Luftfeuchte. Die Home-Kachel *Offene Fenster/Türen* listet die offenen mit Namen, die Status-Kachel zählt sie, z. B. „2 🚪“
  - **🔋 Batterie:** der Ladestand des Sensors steht auf der Batterieseite unter *Sensor-Batterien*
  - **⚡ Energie / 📦 Extra:** die beiden freien Seiten; jeder Sensortyp kann dort erscheinen
  - **🌦 Wetter (Außen):** der Sensor ist das Außenthermometer (z. B. ein Ruuvi-Tag draußen). Die gemessene Temperatur und Luftfeuchte stehen auf der Wetterseite unter der Vorhersage-Temperatur und unten in der Wetter-Kachel
- Die Haken heißen so, wie du die Seiten benannt hast, und tragen ihr Symbol. Ist eine Seite ausgeschaltet, steht „(Seite aus)“ dahinter.
- Seiten wie Sensoren, Licht, Schalter, Energie und Extra sind gleich aufgebaut: Lichter und Schalter oben als Karten zum Bedienen, Kontakte und Klima-Sensoren darunter als Zeilen mit Wert.
- Kontakte, die auf keiner dieser Seiten stehen, erscheinen nur als Symbol in der Status-Kachel, solange sie offen sind.
- Für Automationen mit einem Zigbee-Kontakt (SMLIGHT): *Wenn* Topic `camper/zigbee/data/<Adresse>/1/0006/0000`, Schlüssel `data.val`, = `1`.
- Licht per Automation schalten (z. B. Eingangslicht): *Dann senden* an `camper/zigbee/cmd/<IEEE>/1/0006`, Payload `ON` bzw. `OFF`. Die Vorlage *Eingangslicht* trägt die IEEE des ersten angelegten Lichts schon ein, sofern die Sensorliste in dieser Sitzung geöffnet war.

## Heizung über den alde-node

Wer eine Alde statt einer Truma hat, wählt unter *Einstellungen → Sensoren & Topics → Heizung: Steuerung über* den Eintrag **Alde (alde-node)**. Kachel und Heizungsseite (Panel und Webseite) heißen dann *Alde* und zeigen und schalten:

- Raumtemperatur, Warmwasser, Sollwert in 0,5-°C-Schritten, Heizung an/aus
- Warmwasser *Aus / An / Boost*, Gas an/aus, Strom *Aus / 1 / 2 / 3 kW*
- 230 V vorhanden, Außentemperatur (mit Fühler), Störung

Am [alde-node](../../alde/README.md) muss der Bedienteil-Bus auf *Lesen und steuern* stehen. Höhere Strom-Stufen als dort erlaubt lehnt er ab, der Grund steht dann kurz auf der Heizungsseite. Den Zeitplan stellst du auf der Webseite des alde-node ein. Es gilt nur eine Heizung: Mit dieser Auswahl zeigt das Display keinen heater-node und keine Truma-Klimaanlage.

> *Noch nicht an einer Alde getestet.*

## Heizung am Truma-iNet-X-Panel

Hängt die Heizung (Truma Combi oder Alde) an einem iNet-X-Panel, liest der [inetx-node](../../inetx/README.md) sie per Bluetooth aus. Dafür unter *Heizung: Steuerung über* den Eintrag **Truma iNet X (inetx-node)** wählen. Das *Basis-Topic* der Heizung bleibt `camper/heater`.

Kachel und Heizungsseite zeigen Raum, Sollwert, Heizstufe, Warmwasser und Störungen. Die Knöpfe sind gesperrt, bedient wird am Panel. Timer und Freibrennen gibt es dort nicht.

> *Noch nicht an einem echten Panel getestet.*

## Heizung über CampMatic

Statt der eigenen Firmware ([heater-node](../../heater)) kann das Display auch eine **CampMatic-Box** steuern: *Einstellungen → Sensoren & Topics → Topics der Nodes → Heizung: Steuerung über* auf **CampMatic-Box** stellen und als Basis-Topic `campmatic/<Gerätenummer>` eintragen (dreistellige Nummer aus der CampMatic-App, z. B. `campmatic/003`).

Die Box redet mit dem Broker von CampMatic (`campmatic.de:8883`). Damit ihre Werte beim Display ankommen, braucht der Broker, an dem das Display hängt, eine **MQTT-Bridge** dorthin – beim Mosquitto-Add-on von Home Assistant mit der Vorlage von CampMatic, sinngemäß:

```
connection campmatic-<GERAETE_ID>
address campmatic.de:8883
bridge_capath /etc/ssl/certs
remote_username <MQTT_USER>
remote_password <MQTT_PASSWORT>
remote_clientid display-bridge-<GERAETE_ID>
topic # both 0 campmatic/<GERAETE_ID>/ campmatic/<GERAETE_ID>/
```

Zugangsdaten stehen in der CampMatic-App auf der Status-Seite; sie gehören nur auf den Broker, nie ins Repo. Die Client-ID muss sich von der der Box und einer Home-Assistant-Bridge unterscheiden.

| Display | CampMatic-Topic (unter `campmatic/<Nr>/`) |
| --- | --- |
| online/offline | `status` |
| Heizung an/aus | `climate/truma_heizung/mode/state` · Befehl: aus = `mode/command` `off`, an = Solltemperatur senden |
| Solltemperatur | `climate/truma_heizung/target_temperature/state` / `…/command` (`nan` = aus) |
| Warmwasser Aus/Eco/High | `climate/truma_wasser/mode/state` + `target_temperature` (Eco = 40 °C, High = 60 °C) |
| Raumtemperatur, Wassertemperatur | `climate/truma_heizung/current_temperature/state`, `climate/truma_wasser/current_temperature/state` |
| Gebläse | `climate/truma_heizung/fan_mode/state` / `…/command` |

Einschalten schickt nur die Solltemperatur (die zuletzt gesehene, sonst 20 °C): ein zusätzlicher Einschaltbefehl würde den Sollwert der Box auf den Mindestwert zurücksetzen. Freibrennen und Timer gibt es über die Box nicht. **IN ENTWICKLUNG:** Die Topics für Modus, Solltemperatur und Warmwasser stammen aus dem Home-Assistant-Paket von CampMatic; Raum-/Wassertemperatur und Gebläse folgen dem üblichen ESPHome-Schema und sind noch nicht an einer echten Box geprüft.

## Router-Daten (RUT956)

Der RUT956 kann GPS und Mobilfunkwerte selbst per MQTT senden, ganz ohne zusätzliche Firmware. Im Router unter **Services → Data to Server**:

1. Neue Instanz, **Server type: MQTT**, Server `127.0.0.1` (der Broker läuft auf dem Router), Port `1883`, ggf. Benutzer/Passwort.
2. Topic `camper/rut`, Format **Json**, Timer **Period** z. B. 10–60 s (kürzer = Abfahrtscheck reagiert schneller).
3. Datensammlung **Type: GPS** (Breite, Länge, Höhe, Geschwindigkeit in km/h, Genauigkeit, Satelliten, `fix_status`). Der Router packt es als `{"TIME":…,"GPS":{…}}`. Eine zweite Instanz mit **Type: GSM** und Topic `camper/router/mobile` liefert Signal (RSSI, RSRP, SINR), Netzbetreiber und Modemtemperatur.
4. Für die Tür eine Instanz mit dem Digitaleingang (z. B. `din2`, eigener Name „Door“) und Topic `camper/door`: `{"Door":{"name":"din2","type":"Digital In","state":"open"|"close","custom_name":"Door"}}`.

`camper/rut` und `camper/door` nutzt der [Abfahrtscheck](warnungen.md#warnungen) ab Werk. Das GPS-Topic kann man zusätzlich unter *Einstellungen → 🌦 Wetter → GPS per MQTT* eintragen, dann folgt das Wetter dem Fahrzeug. Alle Topics: [docs/TOPICS.md](../../../docs/TOPICS.md).

Das GSM-Topic ist am Display unter *Einstellungen → 🌦 Wetter → Mobilfunk-Signal per MQTT* eingetragen (Vorgabe `camper/router/mobile`). Daraus zeigt die Kopfzeile links neben dem Datum fünf Signalbalken mit dem Netz („LTE“, „5G“ …). Gezählt wird nach RSRP (≥ −80 dBm = 5 Balken, je 10 dB weniger einer weniger), ohne RSRP nach RSSI; die Schlüssel werden automatisch gesucht (`rsrp`, `rssi`, `signal`, `conntype`, `network_type` …). Kommt 5 Minuten nichts vom Router oder ist das Feld leer, zeigen die Balken die WLAN-Stärke des Displays mit WLAN-Symbol.

Am Display dann im **Topic-Finder** `camper/router/#` starten und die gewünschten Werte per Klick als Kacheln anlegen. Die genauen JSON-Schlüssel hängen von der Router-Firmware ab; der Finder zeigt sie an.
