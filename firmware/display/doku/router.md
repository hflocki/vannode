# Display-Node: Router (Teltonika)

← [Display-Node](../README.md) · Teltonika-Router mit RutOS 7.20 oder neuer direkt über seine Web-API: Mobilfunk, Verbindungen, Datenvolumen, GPS – und auf Wunsch eine Automatik, die das Datenvolumen der SIM-Karten schont.

> **Status: neu und noch wenig getestet.** Geschrieben nach der API-Beschreibung von Teltonika für RutOS 7.24 (API 1.16) und 7.26 (API 1.18). Rückmeldungen mit anderen Routern sind willkommen.

## Was es kann

- **Anzeigen** (Seite *Router* am Display, auf der Webseite unter *Ansehen* → *Router*): Modell und Firmware, Internet ja/nein, Netz und Land, Roaming, aktive SIM, Technik und Band, Signal (RSRP, SINR), alle WAN-Verbindungen mit ihrem Zustand (online, Bereitschaft …), Datenlimits des Routers mit Balken, GPS-Position und Tempo.
- **Signalbalken** in der Kopfzeile direkt vom Router (ohne MQTT-Topic).
- **GPS** des Routers für Wetter und Fahrterkennung (Abfahrtscheck), ohne „Data to Server“ einrichten zu müssen.
- **Parkplatz:** Endet eine Fahrt, merkt sich das Display Position und Uhrzeit (bleibt über Neustarts erhalten) und zeigt sie mit Link zur Karte. Den Ortsnamen holt es von OpenStreetMap, sobald Internet da ist.
- **Antenne ausrichten:** *Start* misst 5 Minuten lang alle paar Sekunden und zeigt den Verlauf mit Bestwert (RSRP, näher an 0 ist besser), auf der Webseite, am Display und auf der Router-Seite des [Pocket-Node](../../pocket/README.md). So lässt sich die Antenne draußen drehen und das Signal dabei ablesen.
- **Datenverbrauch** heute und in diesem Monat, wie ihn der Router zählt.
- **Hinweis auf die Anmeldeseite:** Ist der WLAN-Uplink verbunden, hat aber laut Failover-Prüfung seit einer Minute kein Internet, fehlt oft die Anmeldung beim Campingplatz-WLAN. Mit *WLAN zuerst* kommt der Hinweis auch als Warnung.
- **WLANs in der Nähe:** Liste mit Signal, gesucht mit dem WLAN des Routers. Verbinden geht nur in der Oberfläche des Routers (Knopf daneben): Ein falsches Passwort kann dort auch das eigene WLAN des Routers abschalten, solange der Client keine Verbindung hat. Client und eigenes WLAN teilen sich je Funkmodul einen Kanal.
- **Stellplätze auf der micro-SD-Karte** (ab Werk aus), siehe [unten](#stellplätze-auf-der-sd-karte).
- **Warnung per SMS** (ab Werk aus), siehe [unten](#warnungen-per-sms).
- **Knöpfe:** SIM wechseln, Mobilverbindung neu aufbauen, Modem neu starten, Datenzähler löschen. Ohne Automatik zusätzlich SIM 1 / SIM 2 an und aus.
- **Automatik** (optional):
  - **WLAN zuerst** (optional, nur mit WLAN-Uplink): Mobile Daten sind nur an, solange der WLAN-Uplink (z. B. Alfa Camp Pro) kein Internet hat. Hat er wieder Internet, gehen die SIMs aus und verbrauchen nichts.
  - **Länder je SIM:** Jede SIM darf *nie*, *in der EU/EWR*, *in der EU/EWR + Schweiz + UK* oder *überall*. Dazu eine Liste weiterer Länder als MCC. So darf z. B. SIM 1 (Prepaid) nur in der EU und SIM 2 (Weltweit-Tarif) überall.
  - **SIM-Wechsel:** Ist die aktive SIM im Land nicht erlaubt, die andere schon, wechselt der Router auf die andere. Meldet der Router über die SIM 4 Minuten lang kein Internet, wird die andere probiert (wenn sie erlaubt ist).
  - **Schnellschalter:** *Auto* / *Aus* / *An* für die mobilen Daten und *Kurz freigeben* (15 min, 30 min, 1 h), z. B. für einen Wetterbericht.
- **Warnungen** (Art *Router / Mobilfunk*, auch als Push): Datenvolumen ab einstellbarem Anteil, SIM in diesem Land gesperrt, nach dem Anhalten ohne WLAN-Uplink („WLAN suchen?“, 20 Minuten lang), Router 5 Minuten nicht erreichbar.

## Welche Router

Teltonika-Router mit Web-API und **RutOS 7.20 oder neuer**, empfohlen 7.24 oder neuer, z. B. RUT956 (RUT9M), RUT241, RUTX11, RUTX50, RUTM50. Die Version steht im Router unter *System → Firmware*, z. B. `RUT9M_R_00.07.24.12` = 7.24.12.

| RutOS | Was geht |
| --- | --- |
| ab 7.20 | alles |
| 7.7 bis 7.19 | alles außer *SIM wechseln* (auch kein automatischer SIM-Wechsel) |
| 7.6 | zusätzlich fehlt die Internet-Prüfung des Routers |

Die Angaben stammen aus der API-Beschreibung von Teltonika für RUT956 und RUTX50. Getestet werden soll mit:

| Router | Firmware |
| --- | --- |
| RUT956 | RUT9M_R_00.07.24.x |
| RUTX50 | RUTX_R_00.07.26.x |

Router mit RutOS 6 oder älter haben diese API nicht.

Eine **eSIM** (SIM 3, z. B. beim RUT956 möglich) wird angezeigt, aber von der Automatik und der Länder-Regel nicht geschaltet.

## Am Router einrichten

1. **Eigenen Benutzer anlegen** (*System → Administration → User settings*): z. B. `vannode` mit eigenem Passwort. Nicht `admin` nehmen – das Passwort steht dann zwar nur im Display, aber ein eigener Benutzer lässt sich jederzeit sperren. Der Benutzer braucht Lese- und Schreibrechte für *Network / Mobile*, *Interfaces*, *Failover*, *Data limit* und *GPS* (oder die Gruppe *root*).
2. **API-Zugriff:** Die Web-API ist bei RutOS 7 eingeschaltet, sobald die Weboberfläche erreichbar ist. Das Display spricht HTTPS mit dem selbst signierten Zertifikat des Routers (das Zertifikat wird nicht geprüft, das Display vertraut der eingetragenen Adresse).
3. **Failover** (nur mit WLAN-Uplink, *Network → Failover*): den WLAN-Uplink (bei der Alfa Camp Pro meist der LAN-Port als *WAN*, bei WLAN-Client *ifWan*) vor die SIMs stellen und dort die **Verbindungsprüfung** (Ping) einschalten. Daran erkennt das Display, ob der Uplink wirklich Internet hat und nicht nur verbunden ist.
4. **Grundschutz: Datenlimit je SIM** (*Network → Mobile → Data limit*). Das Display zeigt die Limits an und warnt; ist das Display aus, schützt das Limit im Router trotzdem.
5. **GPS** einschalten (*Services → GPS*), wenn Wetter und Fahrterkennung den Router als Quelle nutzen sollen.

## Im Display einrichten

Webseite → *Einstellungen → Dienste → Router (Teltonika)*:

| Einstellung | Wirkung |
| --- | --- |
| Router abfragen | schaltet die Anbindung ein und blendet die Seite *Router* ein (am Display und auf der Webseite unter *Ansehen*; ausblenden unter *Anzeige → Seiten*) |
| Adresse des Routers | z. B. `192.168.1.1` (HTTPS). Nur wenn der Router kein HTTPS spricht: `http://192.168.1.1` |
| Abfrage alle … s | 10–300, Standard 30. Kürzer belastet den Router mehr |
| Benutzer / Passwort | der Benutzer von oben. Das Passwort bleibt im Display, es steht in keiner Sicherung |
| GPS des Routers nutzen | Position für das Wetter und Tempo für den Abfahrtscheck. Nicht, wenn ein Victron Cerbo GX als GPS-Quelle eingestellt ist |
| Automatik | erst einschalten, wenn die Anzeige stimmt (Reiter *Router*). Ohne Automatik schaltet das Display nichts von selbst |
| WLAN zuerst | nur für Camper mit WLAN-Uplink (z. B. Alfa Camp Pro, WLAN-Client des Routers): mobile Daten nur, wenn der Uplink kein Internet hat. Ab Werk aus = mobile Daten immer an, es gilt nur die Länder-Regel |
| WLAN-Uplink | die bevorzugte Verbindung. *Automatisch* = die WAN-Verbindung ohne SIM mit der höchsten Priorität. Die Liste füllt sich nach der ersten erfolgreichen Abfrage |
| Warnung ab Datenvolumen | Anteil am Datenlimit des Routers, 0 = keine Warnung |
| SIM 1 / SIM 2 erlaubt in | nie · EU/EWR · EU/EWR + Schweiz + UK · überall |
| Weitere erlaubte Länder | MCC mit Komma, z. B. `228,234` (Schweiz, UK) oder `286` (Türkei) |
| Weiteres Gerät | Adresse, z. B. der Alfa Camp Pro; ergibt einen Link auf der Router-Seite |
| Stellplätze mitschreiben | siehe [Stellplätze auf der SD-Karte](#stellplätze-auf-der-sd-karte) |
| Wichtige Warnungen als SMS | siehe [Warnungen per SMS](#warnungen-per-sms) |
| Nach dem Anhalten erinnern | nur mit *WLAN zuerst*: Warnung „Angehalten ohne WLAN-Uplink: WLAN suchen?“ für 20 Minuten nach dem Ende einer Fahrt, solange der Uplink kein Internet hat |

Die Push-Priorität der Router-Warnungen steht unter *Dienste → Pushover* (Art *Router / Mobilfunk*).

## Stellplätze auf der SD-Karte

Mit *Stellplätze auf der micro-SD-Karte mitschreiben* legt das Display eine Liste auf der Karte an, nie im eigenen Speicher:

- Steht der Camper nach einer Fahrt **3 Stunden**, kommt eine Zeile in `/vannode/stellplaetze.csv`: Datum, Uhrzeit, Ort, Land, Breite, Länge und ein Link zur Karte. Kürzere Pausen zählen nicht. War das Display zwischendurch aus, holt es den Eintrag nach.
- Voraussetzung sind GPS des Routers und Fahrterkennung ([Abfahrtscheck](warnungen.md)). Nur am 4″-Display (das 7″ hat noch keinen geprüften Kartenanschluss), Karte mit FAT32.
- Ohne Karte versucht das Display es alle 10 Minuten wieder, bis zur nächsten Fahrt.
- Auf der Router-Seite zeigt *Anzeigen* die letzten 15 Einträge, *CSV herunterladen* lädt die Datei (Trennzeichen Semikolon, öffnet sich direkt in Excel oder LibreOffice). Einträge löschen: Datei am Rechner bearbeiten.

> *Noch nicht am Gerät getestet.*

## Warnungen per SMS

Hat der Router kein Internet, kommt auch keine Pushover-Nachricht durch. Mit *Wichtige Warnungen als SMS* sendet das Display sie dann über den Router an die eingetragene Nummer:

- nur Warnungen mit Priorität *Hoch* oder *Notfall* (einstellbar je Art unter *Dienste → Pushover*, auch wenn Pushover selbst aus ist),
- nur, wenn der Router selbst „kein Internet“ meldet, und höchstens **5 SMS in 24 Stunden** (die Test-SMS zählt mit). Jede SMS kostet nach dem Tarif der SIM; reine Daten-SIMs können oft keine senden.
- Der API-Benutzer braucht dafür Schreibrechte für *Mobile Utilities / Messages*.
- Die Nummer bleibt im Display und steht nicht in der Sicherung.

> *Noch nicht mit einem echten Router getestet.*

## So entscheidet die Automatik

Bei jeder Abfrage:

1. **Hat der WLAN-Uplink Internet?** Ja, wenn der Failover des Routers ihn als *online* meldet. Ohne Failover-Daten: Router hat Internet und keine SIM ist online. Damit kurze Aussetzer nichts umschalten, gilt „kein Internet“ erst nach 1 Minute und „Internet“ erst nach 2 Minuten.
2. **Werden mobile Daten gebraucht?** Bei *Auto* mit *WLAN zuerst*: nur ohne WLAN-Uplink. Bei *An* oder *Kurz freigeben*: ja. Bei *Aus*: nein.
3. **Welches Land?** Der Ländercode (MCC) der Funkzelle, in die das Modem eingebucht ist. Das Modem bucht sich auch bei ausgeschalteten mobilen Daten ein, das Land ist also bekannt, bevor Daten fließen.
4. **Je SIM:** an, wenn gebraucht **und** im Land erlaubt, sonst aus. Ist das Land noch unbekannt (Modem sucht noch), schaltet die Automatik keine SIM **ein** (außer *überall*) und lässt eine laufende an.
5. Ist die aktive SIM gesperrt und die andere erlaubt: SIM wechseln (höchstens alle 5 Minuten).

Jede Verbindung wird höchstens alle 30 s geschaltet. Was die Automatik zuletzt getan hat, steht auf dem Reiter *Router* und im Ereignis-Log (*Einstellungen → Nodes → Ereignisse*).

**Wenn das Display aus ist:** Die SIMs bleiben, wie sie gerade sind. Deshalb im Router das Datenlimit als Grundschutz setzen. Im Ausland ohne Display: vorher am Display *Aus* wählen.

Geschaltet wird die Mobilfunk-Schnittstelle der SIM (`mob1s1a1`, `mob1s2a1` …) über *enabled*, also dasselbe wie der Schalter in *Network → Interfaces*.

## MQTT

Das Display sendet den Zustand als JSON unter `<Display>/router` und nimmt Befehle unter `<Display>/cmd/router/…` an (Modus, Freigabe, SIM an/aus, SIM wechseln, Modem neu starten …). Alle Topics und Felder: [TOPICS.md](../../../docs/TOPICS.md#display-camperdisplay).

## Fehlersuche

| Meldung | Ursache |
| --- | --- |
| Router nicht erreichbar | Adresse falsch, Display in einem anderen Netz, Router bootet |
| Anmeldung abgelehnt | Benutzer oder Passwort falsch, Benutzer ohne Rechte |
| Nicht vorhanden: /… | Diese Firmware kennt den Teil der API nicht (ältere RutOS-Version). Bitte mit Router-Modell und Firmware melden |
| SIM in der Liste fehlt | Im Router gibt es für diese SIM keine Mobil-Schnittstelle (*Network → Interfaces*, Protokoll *Mobile*) |
| Internet „unbekannt“ | Die Internet-Prüfung des Routers ist aus und der Failover überwacht keine Verbindung. Eines von beiden im Router einschalten |
| kein Datenlimit im Router eingerichtet | *Datenzähler löschen* geht nur mit einem Datenlimit je SIM (*Network → Mobile → Data limit*) |
| Land bleibt leer | Modem nicht eingebucht (keine SIM, kein Netz) |
| WLAN-Uplink nie „online“ | Im Failover des Routers die Verbindungsprüfung für den Uplink einschalten |

Die serielle Ausgabe des Displays zeigt jede Anfrage mit `[rutos]`.

## Danke

Die Idee, die Abläufe aus der Praxis und der Hinweis auf die API kommen aus der Community; als Vorlage für die API-Aufrufe diente die Home-Assistant-Integration [tailgatelabs/ha-rutos-integration](https://github.com/tailgatelabs/ha-rutos-integration) (MIT), für Datenverbrauch, WLAN-Suche und SMS auch [BetaHydri/teltonika-control-ha](https://github.com/BetaHydri/teltonika-control-ha) (MIT).
