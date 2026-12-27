# Display-Node: Seiten und Kacheln

← [Display-Node](../README.md) · Wie das Display seine Werte zeigt: Startseite, Kacheln, eigene Seiten und die Einstellungsseite im Browser.

## Seiten und Kacheln

Unter *Einstellungen → Seiten & Kacheln* beliebig viele eigene Seiten (max. 8) mit Kacheln (max. 40) anlegen. Jede Kachel erscheint auf dem Display und auf der Webseite.

| Typ | Anzeige | sendet |
| --- | --- | --- |
| Wert | Wert + Einheit | – |
| Schalter | An/Aus + Schalter | `Payload EIN` / `Payload AUS` an das Befehls-Topic |
| Taster | Knopf | `Payload` |
| Regler | Schieberegler (Min/Max/Schritt) | `Payload` mit `{v}` als Platzhalter, leer = nur die Zahl |

- **Status-Topic** ist das Topic, das gelesen wird; Wildcards sind hier nicht erlaubt.
- **JSON-Schlüssel** holt einen Wert aus JSON, auch verschachtelt (`update.state`). Leer = ganzer Payload.
- **Befehls-Topic** leer = Status-Topic + `/set` (Zigbee2MQTT-Konvention).

**Beispiel Zigbee2MQTT:**

| Kachel | Typ | Status-Topic | Schlüssel | Befehl |
| --- | --- | --- | --- | --- |
| Innentemperatur | Wert | `zigbee2mqtt/Sensor Wohnraum` | `temperature` | – |
| Licht Küche | Schalter | `zigbee2mqtt/Licht Küche` | `state` | `{"state":"ON"}` / `{"state":"OFF"}` |
| Dimmer | Regler 0–254 | `zigbee2mqtt/Licht Küche` | `brightness` | `{"brightness":{v}}` |

Am schnellsten geht es mit dem **Topic-Finder**: Filter `zigbee2mqtt/#` starten, kurz warten (retained Werte kommen sofort, andere bei der nächsten Änderung), dann beim gewünschten Gerät auf einen Schlüssel klicken. Für `state` und `brightness` werden Schalter bzw. Regler mit den passenden Befehlen vorbelegt. Danach *Seiten speichern*. Der Finder hört höchstens 15 Minuten mit und ignoriert `zigbee2mqtt/bridge/…`.

**Geräte mit Home-Assistant-Discovery** (ESPHome, Tasmota, Shelly, OpenMQTTGateway, zigbee2mqtt …): im Topic-Finder auf **Discovery** tippen. Das Display liest die Anmeldungen unter `homeassistant/…/config` (Sensor, Binärsensor, Schalter, Licht an/aus) und zeigt je Wert Name, Einheit und Topic. *+ Kachel* legt eine Kachel mit dem richtigen Status-Topic und Schlüssel an; Schalter bekommen das Befehls-Topic und die Befehle des Geräts, Binärsensoren einen deutschen Anzeigetext (z. B. `ON=offen,OFF=zu` bei Türen). Die Geräte müssen ihre Anmeldung „retained“ senden (bei ESPHome und Tasmota Standard). Eigene VanNode-Geräte erscheinen dort nicht.

## Als App aufs Handy

Die Webseite des Displays lässt sich wie eine App auf den Startbildschirm legen: VanNode-Symbol, eigenes Fenster ohne Adressleiste.

- **iPhone/iPad (Safari):** Seite öffnen → Teilen → *Zum Home-Bildschirm*. Startet danach im eigenen Fenster.
- **Android (Chrome):** Seite öffnen → Menü ⋮ → *Zum Startbildschirm hinzufügen*. Über `http://` legt Chrome nur eine Verknüpfung an, die im Browser öffnet; ein eigenes App-Fenster gibt es bei Chrome nur über `https://`.
- Unterwegs geht das über Tailscale genauso (Adresse des Displays im Tailnet statt der lokalen).
- Ist der Login an, fragt die App beim ersten Start nach Benutzer und Passwort der Webseite. Ohne Netz zeigt sie nichts an, es gibt keine Offline-Kopie.
- Kommt das Handy aus dem Ruhezustand zurück, baut die Seite die Verbindung von selbst neu auf (keine alten Werte mehr nach dem Aufwachen).

## Warnung an einer Kachel (z. B. Landstrom)

Kacheln vom Typ *Wert* und *Schalter* können eine Warnung auslösen. Sie erscheint wie die anderen Warnungen in der Status-Kachel, im gelben Band und per Pushover.

| Feld | Wirkung |
| --- | --- |
| Anzeige umbenennen | nur Typ *Wert*: empfangene Texte anders anzeigen, z. B. `close=Zu, open=Offen` (Groß-/Kleinschreibung egal) |
| Warnung | keine, *wenn Wert unter …* / *über …* den Grenzwert, oder *wenn Wert gleich …* einem Text (empfangen oder angezeigt, z. B. `open`) |
| Warnen, wenn keine Daten seit | Minuten ohne Nachricht auf dem Status-Topic, 0 = aus |
| Warntext | erscheint statt „<Name> zu niedrig/hoch“, z. B. „Landstrom weg“ |

**Türkontakt am RUT956** (Eingang als MQTT, z. B. Topic `camper/door` mit `{"Door":{"name":"din2","type":"Digital In","state":"close",…}}`): Kachel *Wert*, Status-Topic `camper/door`, Schlüssel `Door.state`, Anzeige umbenennen `close=Zu, open=Offen`, Warnung *wenn Wert gleich* `open`, Warntext `Tür offen`. Den genauen Text für „offen“ zeigt der Topic-Finder, sobald die Tür einmal offen war.

**Landstrom mit einer Tuya-Zigbee-Messzange** (über Zigbee2MQTT): Kachel *Wert* mit Status-Topic `zigbee2mqtt/<Name der Zange>`, Schlüssel `voltage`, Einheit `V`. Warnung *wenn Wert unter* `180`, Warntext `Landstrom weg`. Viele dieser Zangen hängen selbst am 230-V-Netz und schweigen, wenn der Landstrom fehlt. Deshalb zusätzlich *Warnen, wenn keine Daten seit* `10` Minuten eintragen; im Topic-Finder sieht man, wie oft die Zange sendet. Wer nur die Leistung hat, nimmt den Schlüssel `power` und warnt z. B. unter `1` W.

## Sensorseiten (Sensoren, Energie, Extra)

Lichter und Schalter stehen oben als große Karten zum Bedienen. Kontakte und Klimasensoren folgen als kleine Kacheln, 4 pro Reihe (16 ohne Scrollen): Symbol links oben in der Zustandsfarbe (grün zu, gelb offen, grau keine Daten), rechts oben „zu“/„offen“ bzw. die Temperatur, darunter der Name in bis zu zwei Zeilen. Ein offener Kontakt färbt die ganze Kachel dunkelgelb. 5 pro Reihe: `#define DEV_TILE_COLS 5` in `config_local.h` (Namen brechen dann früher um).

## Farben in der Übersicht

Panel, Webseite und Pocket-Node nutzen dieselbe Palette: dunkle Flächen, Grün = OK, Gelb = bitte ansehen, Rot = Fehler, Blau = Bedienung. Die Werte stehen als `C_*` in `ui.cpp`, in `firmware/_common/web/camper-theme.css` und als `COL_*` im Pocket-Node.

Alle Kacheln folgen demselben Aufbau: oben ein farbiger Kreis mit Symbol und der Titel, links groß der Wert, unten eine Zeile mit Details, rechts eine Grafik – ein Farbkreis mit Symbol (Heizung, MaxxFan, Status), die Libelle (Level), ein großes Wettersymbol oder die Tank-/Gasflaschen-Zeichnung. Ist ein Gerät offline oder aus (Heizung), wird sein Kreis grau. Temperaturen auf Kacheln stehen kurz als „19,7°“.

**Home auf der Webseite:** Die Webseite hat eine eigene Kachel-Auswahl unter *Einstellungen → Home auf der Webseite*, unabhängig von den 3 × 3 Kacheln am Display. Feste Plätze je Gruppe: Tanks 4, Klima 4, Temperatur 2, Energie 2, Fahrzeug 4. Jeder Platz kann jede Kachel zeigen (auch MQTT-Kacheln); „(leer)“ lässt den Platz frei, eine Gruppe ohne Kacheln fällt weg. MQTT-Kacheln ohne Platz stehen darunter unter „Eigene Kacheln“. Am PC stehen 4 Kacheln nebeneinander, am Handy 2.

**Home am Display bearbeiten:** Unter *Einstellungen → Home am Display* steht das Raster wie am Panel (4″: 3 × 3), rechts daneben alle Kacheln zur Auswahl (am Handy darunter). Eine Kachel aus der Liste antippen setzt sie auf den markierten Platz – ist keiner markiert, auf den ersten freien –, oder sie direkt auf einen Platz ziehen. Einen Platz antippen markiert ihn; dann lässt sich auch „(leer)“ wählen. Zum Umsortieren eine Kachel gedrückt halten und auf einen anderen Platz ziehen (am Rechner einfach ziehen), die beiden tauschen. Danach *Speichern*.

**7″-Panel (800 × 480):** Die Seiten haben dort ein eigenes Layout in zwei Spalten: Heizung (links Temperaturen, Ein/Aus und Status, rechts Soll, Gebläse, Warmwasser), MaxxFan (links Tasten, rechts Stufe und Richtung), Dachhaube (links Zustand und Voreinstellungen 2 × 2, rechts Position), Wetter (links aktuelles Wetter, Sonne, Markise, rechts Details und die nächsten Tage) und die Geräteseiten. Temperaturen und Batterien stehen zu zweit nebeneinander. Die Übersicht hat 5 × 3 Kacheln in derselben Größe wie am 4″-Panel.

**Rastergröße:** `OV_COLS` und `OV_ROWS` in `config.h` (Standard 3 × 3 für das 4″-Panel). Für ein größeres Display in `config_local.h` z. B. `#define OV_COLS 4` und `#define OV_ROWS 3` setzen; Panel und Webseite richten sich danach.

**Klimaanlage (Truma Aventa):** Eigene Seite *Klima* (ab Werk aus, einschalten unter *Einstellungen → Display & Seiten*), aufgebaut wie die Seite *Truma*: Temperatur am Gerät und Zustand, Betrieb (Aus, Kühlen, Auto, Lüften) und Solltemperatur (16–31 °C, Auto 18–25 °C). Ohne Landstrom steht dort „kein Landstrom“, ohne gemeldete Klimaanlage „Keine Klimaanlage gemeldet“. Die Daten kommen über den heater-node. Die Kachel *Klima* ist frei wählbar (nicht automatisch auf Home), zeigt dasselbe kurz und öffnet die Seite *Klima*; wer sie auswählt, bekommt die Seite automatisch mit eingeschaltet. Kachel und Seite bleiben auch ohne gemeldete Klimaanlage stehen. Mit der CampMatic-Box gibt es keine Klimasteuerung.

**Kacheln von den BLE-Nodes:** *Alarm* (WiPro III), *Kühlschrank* (WCS), *Wasserpumpe* (CaraWater), *Shelly* (Bluetooth), *Reifendruck* und *Fahrzeug* (OBD2) zeigen die Werte des jeweiligen Plugins (erste Instanz, `…/wipro/…`, `…/fridge/…`, `…/pump/…`, `…/shelly/…`, `…/tpms/…`, `…/obd/…`) von BLE-Node 1, 2 oder 3 – nur Anzeige, gesteuert wird auf der Webseite des BLE-Nodes. Sie stehen am Display und auf der Webseite zur Auswahl.

**Sprache der Webseite:** Deutsch ist Standard. Unter *Einstellungen → System* auf der Karte *Firmware- & Web-Update* stellst du unter *Sprache dieser Seite* Englisch ein (gilt in diesem Browser, auch mit der fertigen `.bin`). `#define UI_LANG "en"` in `config_local.h` ändert die Werkseinstellung. Das Panel selbst bleibt deutsch.

**Batterie- und Temperatur-Kachel:** Unter *Einstellungen → Home am Display* bestimmt die erste Zeile („groß“), welche Batterie bzw. welcher Sensor groß angezeigt wird; die weiteren erscheinen klein mit ihrem Symbol darunter (Batterie: 2, Temperatur: 4). Alle stehen auf den Seiten Batterie und Temperatur. Die Batterie zeigt eine Segmentanzeige aus 13 Feldern von Rot nach Grün – nach Ladezustand, bei Batterien ohne Ladezustand (z. B. BM2 an der Starterbatterie) nach Spannung von 11,8 V (leer) bis 12,8 V (voll). Die Segmentanzeige steht auch auf der Seite Batterie. Die Restlaufzeit steht mit Uhr-Symbol (statt „noch …“) auf Kachel und Batterieseite. Die Symbolfarbe richtet sich nach dem gewählten Symbol (z. B. Schneeflocke hellblau, Auto grau, Haus grün, Sonne gelb).

Gas wird als Gasflasche, Frisch- und Grauwasser als Tank mit Skala (25/50/75 %) gezeichnet, die sich von unten füllen. Die Füllung färbt sich nach Zustand: Frischwasser gelb unter 25 %, rot unter 10 %; Gas rot unter 15 %; Grauwasser gelb ab 70 %, rot ab 85 %. Die Prozentzahl wird nur im kritischen Bereich rot. Die Level-Kachel zeigt neben „Eben“/„Schief“ eine kleine Libelle, deren Punkt mit Nick und Roll wandert (Rand = 5°); darunter stehen P (Pitch/Nick) und R (Roll). Zahlen stehen überall mit Dezimalkomma. Ist ein Gerät offline, erscheinen seine Werte grau.

**Level-Seite** (Display und Webseite gleich, ebenso die Pocket-Node): das Fahrzeug von oben, „vorne“ oben. An jedem Rad steht die Keilhöhe in cm vom Levelsensor (`wedge_fl/fr/rl/rr`). Räder, die einen Keil brauchen, und ihre Zahl sind orange. In der Mitte ein Zielring, der Punkt wandert zur tiefen Seite (Rand = 3°) und ist grün, wenn das Fahrzeug eben steht. Rechts „Eben“ / „Nicht eben“, darunter *Quer* („0,9° rechts tief“) und *Längs* („eben“, innerhalb der Toleranz). Unten der Satz zum Unterlegen, z. B. „Rechts vorne 3 cm, links hinten 1 cm, rechts hinten 4 cm unterlegen“. Tara am Display lange drücken.

## Einstellungen (Webseite)

**Aufbau der Webseite:** dunkel und ruhig, Farbe nur für Zustände (grün OK, gelb Hinweis, rot Fehler) und Blau für Bedienung, Symbole als SVG statt Emojis. Vier feste Bereiche, am Handy als Leiste unten, ab 1000 px Breite links:

| Bereich | Inhalt |
| --- | --- |
| Home | Übersicht (Kacheln nach Tanks, Klima, Energie, Fahrzeug und eigene Kacheln, Warnungen als gelbes Band oben) · Warnungen |
| Steuern | Truma · Klima · MaxxFan · Dachhaube · Licht · Schalter |
| Ansehen | Temperatur · Batterie · Level · Wetter · Sensoren · Energie · Extra · Router · eigene Seiten |
| Einstellungen | alles, was sich einstellen lässt (siehe unten) |

Hat ein Bereich mehrere Seiten, stehen sie ab 1000 px Breite als Reiter über dem Inhalt. Am Handy öffnet ein Tipp auf *Steuern*, *Ansehen* oder *Einstellungen* ein Menü von unten mit allen Seiten bzw. Gruppen; zum Schließen nach unten wischen, daneben tippen oder noch einmal auf den Bereich tippen. *Home* behält seine zwei Reiter. Abgeschaltete Seiten fehlen. Die Symbolleiste des Panels stellst du davon unabhängig unter *Anzeige → Seiten & Symbolleiste* ein.

**Schnell** oben rechts öffnet die Schnellaktionen: Helligkeit, Bildschirm aus/an, Nachtmodus, IP, Firmware und Verbindung, Neustart.

**Geräte:** Die Liste kommt aus `camper/+/status` und `camper/+/info`. Antippen einer Zeile zeigt IP, letzten Neustart, Topics und den Namen der Firmware-Datei. Ob es neuere Firmware gibt, fragt der Browser bei GitHub nach (Releases `<gerät>-v<version>`, 6 Stunden zwischengespeichert); ohne Internet am Handy fehlt nur dieser Hinweis. *Löschen* entfernt einen alten Eintrag vom Broker.

**Einstellungen:** oben die Gruppen als Reiter wie in den anderen Bereichen, darunter die Bereiche der gewählten Gruppe (nur wenn es mehrere gibt). Ab 1000 px Breite stehen die Gruppen stattdessen links im Menü unter *Einstellungen*, oben bleiben nur die Bereiche; das Suchfeld steht dann in der Kopfzeile. Das Suchfeld sucht in Titeln, Beschriftungen und Werten (Treffer gelb markiert, Enter springt zum ersten). Geänderte Felder werden gelb umrandet, am Reiter von Bereich und Gruppe steht ein Punkt. Unten erscheint eine Leiste mit **Verwerfen** und **Alle speichern** – sie speichert alle geänderten Bereiche zusammen, auch Sensoren, eigene Seiten und Regeln. Wer die Einstellungen mit offenen Änderungen verlassen will, wird gefragt.

| Gruppe | Inhalt |
| --- | --- |
| Anzeige | Display (Helligkeit, Dimmen, Nachtmodus, Anzeigename) · Seiten & Symbolleiste · Home am Display · Home auf der Webseite · eigene Seiten & MQTT-Kacheln |
| Nodes | alle Nodes im Netz mit Status, Version, Signal, Laufzeit, Link zur Webseite und Updates · Ereignisse · freier Arbeitsspeicher des Displays · weitere Links |
| Sensoren & Topics | Sensoren (Zigbee/Bluetooth) · Topics der Nodes (inkl. Heizung/CampMatic) · Gerätenamen · weitere Links · Topic-Finder |
| Automationen | Regeln, siehe [Automationen](warnungen.md#automationen) · Warnungen & Abfahrtscheck |
| Verbindung | WLAN · MQTT-Broker (mit *Verbindung testen*) · Tailscale |
| Dienste | Wetter · Router (Teltonika) · Pushover |
| System | Gerätename, Login (*Immer*, *Nur im WLAN* = über Tailscale ohne Login, oder *Aus*; ab Werk *Immer* mit `admin` / `admin`; vergessen: `noauth` über USB setzt ihn zurück und stellt *Immer* ein), Zeit, Firmware-Update, Sichern/Wiederherstellen, Neustart · Reiter *Ereignisse* (führt zu *Nodes → Ereignisse*) |

**Nachtmodus** (*Anzeige → Display*): Zwischen *von* und *bis* (volle Stunden, Ortszeit, auch über Mitternacht) leuchtet das Display höchstens mit der Nachthelligkeit. Ohne gültige Uhrzeit bleibt er aus. *Schnell → Nachtmodus* schaltet ihn sofort ein oder aus; das gilt bis zur nächsten Schaltzeit.

**Verbindung testen** (*Verbindung → MQTT-Broker*): Das Display versucht einmal, sich mit den eingetragenen, noch nicht gespeicherten Werten anzumelden, und meldet das Ergebnis (verbunden, Anmeldung falsch, nicht erreichbar). Die laufende Verbindung bleibt dabei bestehen. Leeres Passwortfeld = das gespeicherte.

In der Sensorliste ist jeder Sensor eine Zeile mit Typ, Name und aktuellem Wert; Antippen klappt ihn zum Bearbeiten auf.

Neue Geräte starten ohne Beispielseite. Die frühere Beispielseite „Zigbee“ (Kacheln auf `zigbee2mqtt/…`) bleibt bei bestehenden Geräten erhalten und kann unter *Eigene Seiten & MQTT-Kacheln* gelöscht werden.
