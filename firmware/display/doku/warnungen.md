# Display-Node: Warnungen und Automationen

← [Display-Node](../README.md) · Wann das Display warnt, wie die Warnung aufs Handy kommt (Pushover) und eigene Regeln.

## Warnungen

Die Status-Kachel der Übersicht wird rot und zeigt die Warnungen, solange etwas nicht stimmt:

| Quelle | Wann |
| --- | --- |
| temp-node | `alarm_text` ist nicht leer (Grenzwert eines Sensors länger als die eingestellte Verzögerung verletzt) |
| heater-node | `control_status/heater_error` = `ON`, mit Fehlercode |
| Wetter | Böen ab dem eingestellten Wert (Standard 60 km/h) oder Gewitter, siehe [Wetter](wetter.md#wetter) |
| tanklevel-node | Frischwasser unter 10 %, Gas unter 15 % (einstellbar) |
| Frost | Außentemperatur unter 3 °C (ab Werk aus): gewählter Außensensor, sonst das Wetter |
| Markise | Markise ausgefahren und Böen ab 40 km/h (einstellbar, eigene Grenze unter der normalen Wind-Warnung) |
| Abfahrtscheck | Während der Fahrt: Tür offen, Markise ausgefahren oder ein eigener Kontakt (Fenster, Dachhaube) offen – je Teil eine Warnung, siehe unten |
| Eigene Klimasensoren | Temperatur über „Warnung über °C“ des Sensors, z. B. Zigbee-Sensor im Kühlschrank |
| battery-node | Ladestand unter 20 % (einstellbar, Vorgabe `BAT_WARN_SOC` in `config.h`, mit Restlaufzeit), BM2-Zustand „Schwach“ oder „Kritisch“ (Starterbatterie), BMS meldet einen Fehler – ab battery-node 1.3.1 mit Text, z. B. „Bordbatterie BMS: Zellspannung zu hoch (Stufe 1)“, auch auf der Batterieseite. Batterien ohne Verbindung lösen keine Warnung aus |

Warnungen von Geräten, die `offline` sind, werden nicht gezeigt (alte retained Werte sollen keinen Fehlalarm auslösen). Grenzwerte und Verzögerung der temp-node-Sensoren stellt man direkt in temp-node ein, nicht am Display.

**Grenzwerte und Hysterese** stehen unter *Einstellungen → 🌦 Dienste → ⚠️ Warnungen*: Frischwasser, Gas, Batterie (0 = aus), Frost (an/aus, Grenze in °C), dazu die Hysterese für Füllstände/Batterie (Standard 3 %), Temperaturen (1,0 °C) und Böen (10 km/h). Eine Warnung endet erst, wenn der Wert die Grenze um die Hysterese überschritten hat – so kommt und geht sie nicht bei jedem Messwert knapp an der Grenze.

**Außentemperatur:** Im selben Abschnitt wählst du den Sensor für die Außentemperatur – einen eigenen Zigbee-/Bluetooth-Klimasensor oder einen Sensor von temp-node. Er gilt für die Wetter-Seite, die Wetter-Kachel und die Frostwarnung. „automatisch“ nimmt wie bisher den ersten eigenen Sensor mit dem Haken „Wetter“.

**Markise:** Ohne Kontakt an der Markise setzt du den Zustand von Hand – Knopf auf der Wetter-Seite (Display und Webseite) oder per MQTT `camper/display/cmd/awning` = `ON`/`OFF`/`TOGGLE`. Der Zustand bleibt über einen Neustart erhalten. Gibt es später einen Kontakt (Zigbee-Tür-/Fensterkontakt an der Markise, offen = ausgefahren), wählst du ihn unter „Zustand kommt von“, dann verschwindet der Knopf. Die Böen kommen von Open-Meteo, also so aktuell wie das eingestellte Abrufintervall des Wetters.

**Abfahrtscheck:** Das Display erkennt die Fahrt am GPS des Routers (oder am Cerbo GX, siehe *GPS-Quelle* unter [Wetter](wetter.md#wetter)): Der RUT956 sendet per „Data to Server“ auf `camper/rut` ein JSON mit `GPS.speed` (km/h) und `GPS.fix_status`. Fährt der Camper länger als 10 s schneller als 5 km/h (beides einstellbar) mit GPS-Fix, gilt das als Fahrt. Sie endet nach 2 Minuten Stillstand oder wenn 3 Minuten keine GPS-Daten kommen. Geprüft werden:

- **Tür** vom Topic `camper/door` (Digitaleingang des RUT956 `{"Door":{"state":"open"|"close",…}}` oder einfach `open`/`closed`/`ON`/`OFF`/`1`/`0`); meldet der Eingang verkehrt herum, Haken „umkehren“ setzen
- **Markise** (Schalter oder Kontakt, siehe oben)
- **eigene Kontakte** aus 📡 Sensoren, die auf einer Geräteseite stehen (Fenster, Dachhauben), abschaltbar

Ist während der Fahrt etwas offen, kommt je Teil eine Warnung („Tür offen während der Fahrt“) – im Display, im gelben Band und per Pushover. Die Liste mit allen Punkten steht auf der Seite **Warnungen** (Display und Webseite), auch im Stand. Einstellungen unter *Einstellungen → 🌦 Dienste → ⚠️ Warnungen → Abfahrtscheck*. Die Einheit von `speed` beim RUT956 ist km/h; bitte bei der ersten Fahrt gegenprüfen (Seite Warnungen zeigt die Geschwindigkeit). Zum Testen ohne Fahrt: `python3 tools/mqtt/sim.py --host <broker> depart`.

## Push-Nachrichten (Pushover)

Das Display kann jede Warnung zusätzlich aufs Handy schicken, auch wenn niemand im Camper ist. Es läuft ohnehin immer und sieht alle Warnungen, deshalb sitzt das hier und nicht in den einzelnen Geräten.

1. Bei [pushover.net](https://pushover.net) anmelden, App aufs Handy. Der **User-Key** steht auf der Startseite.
2. Unter *Your Applications → Create an Application* eine Anwendung anlegen (Name z. B. „Camper“). Deren **API-Token** brauchst du.
3. Am Display unter *Einstellungen → Dienste → Pushover*: Token und User-Key eintragen, **Warnungen senden** anhaken, *Einstellungen speichern*, dann **Testnachricht**.

| Einstellung | Wirkung |
| --- | --- |
| Warnungen senden | Eine Warnung wird gesendet, sobald sie 30 s ununterbrochen besteht (`PUSHOVER_STABLE_MS`) |
| Nachricht, wenn eine Warnung vorbei ist | „✅ Kühlschrank zu warm – Wieder in Ordnung“, leise (Priorität −1) |
| Priorität (Standard) | Leise, Normal, Hoch (klingelt auch in den Pushover-Ruhezeiten) oder Notfall – gilt für alle Arten auf „wie Standard“ |
| Dringlichkeit je Warnungsart | Eigene Priorität für Kühlschrank/Temperatur, Heizung, Batterie, Frischwasser, Gas, Frost, Wetter/Markise, Abfahrtscheck, eigene Kacheln, Regeln und Kontakte. Zusätzlich **Aus (nur Display)**: Die Warnung erscheint am Display, geht aber nicht aufs Handy |
| Notfall: wiederholen alle / höchstens für | Ein Notfall (Priorität 2) klingelt alle 300 s erneut, bis er in der App bestätigt ist, höchstens 3600 s lang (Grenzen von Pushover: ab 30 s, bis 3 h). Ist die Warnung vorbei, stoppt das Display die Wiederholung (`cancel_by_tag`) |
| Ruhezeit (unter ⚠️ Warnungen) | Kommt eine Warnung innerhalb dieser Zeit wieder (Standard 30 min), wird sie nicht noch einmal gesendet – auch kein „Erledigt“ |

**Aufbau einer Nachricht** (wie bei Home Assistant): Die Überschrift ist die Warnung selbst mit einem Symbol je Art (🌡️ Temperatur, 🔥 Heizung, 🔋 Batterie, 💧 Wasser, ⛽ Gas, ❄️ Frost, ⛈️ Wetter, 💨 Wind/Markise, 🚐 Abfahrtscheck, 🔔 eigene Kacheln, ⚙️ Regeln, 🚪 Kontakte), der Text der aktuelle Wert oder ein kurzer Hinweis. Beispiel: „💧 Frischwasser niedrig“ / „Aktuell 8 %“. Der Absender („Camper“) und das Symbol links kommen von der Pushover-Anwendung (Name und Icon unter *Your Applications*).

Eine Warnung wird pro Ereignis nur einmal gesendet. Ändert sich nur der Wert („9,2 °C“ → „9,8 °C“), kommt keine neue Nachricht. Geht ein Gerät offline, gilt seine Warnung nicht als erledigt. Ohne WLAN oder bei einem Serverfehler versucht das Display es bis zu 5-mal im Minutenabstand. Token und User-Key lassen sich auch in `config_local.h` vorbelegen (`DEFAULT_PUSHOVER_TOKEN`, `DEFAULT_PUSHOVER_USER`).

## Automationen

Webseite → *Einstellungen* → **⚡ Automationen**. Jede Regel hat:

| Teil | Felder | Beispiel Eingangslicht |
| --- | --- | --- |
| Wenn | Topic, JSON-Schlüssel, Bedingung (= ≠ < >), Wert | `camper/door`, `Door.state`, =, `open` |
| Dann senden | Befehls-Topic und Payload, sofort | `camper/zigbee/led_eingang/set`, `{"state":"ON"}` |
| Wenn nicht mehr erfüllt | Payload und Verzögerung in Sekunden | `{"state":"OFF"}` nach 10 s |
| Zeitraum | immer, von–bis (auch über Mitternacht) oder nur wenn dunkel | nur wenn dunkel |
| Anzeige | Symbol in der Status-Kachel solange erfüllt, optional als Warnung (Pushover) | 🚪 |

- Eine Regel reagiert nur auf **Wechsel**. Der erste empfangene Wert nach dem Start (z. B. retained) löst nichts aus.
- **Von Hand schalten geht immer.** Mit *Nur ausschalten, was diese Regel eingeschaltet hat* (Standard) bleibt ein Licht, das schon an war, an. Das Display liest dazu den Zustand der Lampe auf dem Befehls-Topic ohne `/set` mit (Zigbee2MQTT: `state`).
- Der Zeitraum gilt nur fürs Einschalten; ausgeschaltet wird immer.
- „Nur wenn dunkel“ nutzt Sonnenauf- und -untergang aus dem Wetter (Open-Meteo); ohne Wetterdaten gilt 18 bis 7 Uhr.
- Mehrere Lampen: Regel mit ⧉ kopieren und nur das Befehls-Topic ändern (z. B. später die Markisenbeleuchtung).
- Bis zu 16 Regeln, gespeichert im Display (auch in der Sicherung enthalten). Der Kasten über jeder Regel zeigt live, ob sie erfüllt ist und was sie zuletzt getan hat.
- Nur ein Symbol ohne Aktion (z. B. 🚪 für einen Fensterkontakt): Befehls-Topic leer lassen.
