---
title: Einrichten
---

<a class="back" href="index.html">← Startseite</a>

# Einrichten

Gilt für alle Nodes. Was bei einem Node dazukommt, steht auf seiner Seite unter *Einrichten*.

## In fünf Schritten

1. Gerät [flashen](flasher.md) (einmal per USB mit der `-full.bin`).
2. Am Handy das **Setup-WLAN** des Geräts wählen (Tabelle unten). Die Einstellungsseite öffnet sich meist von selbst, sonst `http://192.168.4.1` eingeben.
3. Anmelden mit `admin` / `admin`.
4. Dein WLAN und die Adresse des MQTT-Brokers eintragen, speichern. Das Gerät startet neu und verbindet sich.
5. **Passwörter ändern** (siehe unten) – die Werte ab Werk sind öffentlich.

Danach ist das Gerät unter `http://<gerät>-node.local` erreichbar und meldet sich am Broker unter `camper/<gerät>/…`. Das Display findet es von selbst.

## Setup-WLAN und Passwörter ab Werk

Ohne eingetragenes WLAN öffnet jeder Node ein eigenes Setup-WLAN. `XXXXXX` sind die letzten Stellen der MAC-Adresse, so lassen sich mehrere Nodes auseinanderhalten.

| Node | Setup-WLAN | Passwort ab Werk | Danach erreichbar unter | Setup-WLAN aktiv |
| --- | --- | --- | --- | --- |
| ble | `BLE-Node-XXXXXX` | `blenode1234` | `http://ble-node.local` (Name im Web-UI änderbar) | immer (abschaltbar) |
| battery | `Battery-Node-XXXXXX` | `battery1234` | `http://battery-node.local` (Name im Web-UI änderbar) | immer (abschaltbar) |
| powerstation | `Powerstation-Node-XXXXXX` | `powerstation1234` | `http://powerstation-node.local` (Name im Web-UI änderbar) | immer (abschaltbar) |
| tanklevel | `Tanklevel-Node-XXXXXX` | `tanklevel1234` | `http://tanklevel-node.local` | immer (abschaltbar) |
| temp | `Temp-Node-XXXXXX` | `camptemp1234` | `http://temp-node.local` | immer (abschaltbar) |
| level | `Level-Node-XXXXXX` | `level1234` | `http://level-node.local` | immer (abschaltbar) |
| maxxfan | `MaxxFan-Node-XXXXXX` | `maxxfan1234` | `http://maxxfan-node.local` | ohne WLAN |
| heater | `heater-node-XXXX` | `truma1234` | `http://heater-node.local` | ohne WLAN oder 60 s ohne Verbindung |
| alde | `Alde-Node-XXXXXX` | `alde1234` | `http://alde-node.local` | ohne WLAN oder 60 s ohne Verbindung |
| inetx | `iNetX-Node-XXXXXX` | `inetx1234` | `http://inetx-node.local` | ohne WLAN oder 60 s ohne Verbindung |
| can | `CAN-Node-XXXXXX` | `cannode1234` | `http://can-node.local` | ohne WLAN oder 60 s ohne Verbindung |
| io | `IO-Node-XXXXXX` | `ionode1234` | `http://io-node.local` | ohne WLAN oder 60 s ohne Verbindung |
| display | `Display-Node-XXXXXX` | `display1234` | `http://display-node.local` | ohne WLAN oder 1 min ohne Verbindung |
| pocket | `Pocket-Node-XXXXXX` | `pocket1234` | `http://pocket-node.local` (nur wach) | ohne WLAN, oder System-Seite: mittlere Taste 3 s |

## Login der Web-Oberfläche

Die Webseiten aller Nodes verlangen eine Anmeldung (HTTP Basic Auth), ab Werk Benutzer **`admin`**, Passwort **`admin`** (beim Pocket-Node für die Update-Seite). Nodes, die vorher ohne Login liefen oder noch den ersten Werks-Login `vannode2026` haben, bekommen admin / admin mit dem Update; ein selbst gesetztes Passwort bleibt unverändert.

- **Ändern:** in der Web-Oberfläche (Pocket-Node: auf seiner Einstellungsseite); leere Felder behalten den gespeicherten Wert.
- **Ausschalten** geht nur am Display: *Immer* oder *Aus*.

## Einmal anmelden

Mit einem gemeinsamen Schlüssel öffnet das Display die Webseiten der Nodes ohne zweite Anmeldung:

1. Am Display unter *Einstellungen → System → Einmal anmelden* einen Schlüssel **erzeugen** oder selbst festlegen (16 bis 64 Zeichen), kopieren und speichern. Er wird später nicht mehr angezeigt.
2. Denselben Schlüssel in jedem Node unter *Einstellungen → Einmal anmelden* eintragen (Pocket-Node: auf seiner Einstellungsseite).
3. Nach spätestens einer Minute öffnet *Webseite ↗* unter *Einstellungen → Nodes* den Node direkt.

- Die eigenen Logins der Nodes bleiben. Direkt aufgerufen, ohne Schlüssel oder mit älterer Firmware fragt ein Node wie bisher.
- Ist der Login am Display auf *Aus*, wird nichts durchgereicht.
- Von unterwegs muss der Node selbst erreichbar sein (Subnet-Router, siehe [Fernzugriff](../firmware/display/doku/fernzugriff.md)), sonst öffnet sich seine Seite nicht.
- Die Anmeldung am Node gilt 12 Stunden nach dem letzten Aufruf, höchstens bis zu seinem Neustart. Ein neuer Schlüssel oder Login beendet sie sofort.
- Der Schlüssel steht nicht in der Sicherung und nicht auf MQTT. Übertragen wird im Netz unverschlüsselt (HTTP), wie beim Login auch.

## Login vergessen

Über USB im seriellen Monitor (115200 Baud) `noauth` senden, dann gilt wieder der Werks-Login. Das geht bei ble, battery, powerstation, tanklevel, temp, level, alde, inetx, io und display. Heizung und MaxxFan haben keine serielle Konsole: dort mit **Erase All Flash** neu flashen (die Einstellungen sind dann weg).

## Passwörter ändern

Die Passwörter oben und der Werks-Login sind öffentlich. Spätestens nach dem ersten Einrichten in der Web-Oberfläche eigene setzen. Wer selbst baut, setzt sie schon vor dem ersten Flashen in `config_local.h` (`DEFAULT_AP_PASSWORD`, `DEFAULT_OTA_PASSWORD`, `DEFAULT_WEB_PASSWORD`, siehe [Selbst bauen](ARDUINO.md#eigene-einstellungen-config_localh)). Das OTA-Passwort gilt für den Netzwerk-Port der Arduino IDE.

**Weiter:** [Betrieb](betrieb.md) – was alle Nodes gemeinsam haben (Update, Sicherung, Ereignisse …).
