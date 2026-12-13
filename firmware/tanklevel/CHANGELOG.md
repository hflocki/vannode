# Änderungen – tanklevel-node

Neueste Version oben. Der Abschnitt einer Version erscheint beim Tag `tanklevel-v<version>` automatisch als Text im GitHub-Release.

Die laufende Version steht in der Web-UI im Tab **WiFi** und in Home Assistant in der Geräteinfo. Bei Änderungen `FW_VERSION` in `config.h` hochzählen.

| Version | Änderungen |
| --- | --- |
| 1.13.4 | **Gemeinsame Web-Bausteine:** Die Reiter *MQTT* und *WiFi* (MQTT, Web-Login, Verbindungsstatus, WLAN, Access Point) sowie Reiter-Umschaltung, Meldungen, WebSocket-Anmeldung und Speichern kommen jetzt aus einem gemeinsamen Baustein (`firmware/_common/web/vannode-net.*`) und sehen auf allen Nodes gleich aus. Funktion und Einstellungen bleiben unverändert. Fehlermeldungen jetzt rot, nach dem Neustart lädt die Seite von selbst neu; *Freier Speicher* erscheint nur, wenn das Gerät den Wert meldet. |
| 1.13.3 | **Eigener Reiter Einstellungen:** Update, Sicherung, Ereignisse, Gerät und *Über VanNode* stehen jetzt in einem eigenen Reiter (wie bei alde und temp), nicht mehr unten im Reiter WiFi. |
| 1.13.2 | Webseite nur Deutsch, Englisch als eigene Datei `tanklevel-node-web-en-v1.13.2.html.gz` im Release. |
| 1.13.1 | **Sprache wählbar:** Auf der Karte *Über VanNode* gibt es jetzt *Sprache dieser Seite* (wie am Gerät, Deutsch, English). Die Wahl gilt in diesem Browser, ohne eigenes Kompilieren; `UI_LANG` in `config_local.h` ist nur noch die Werkseinstellung. Beim Kompilieren prüft `libcheck.cpp` Board-Paket und Bibliotheken. **Erstinstallation ohne Arduino IDE:** Das Release enthält zusätzlich `…-full.bin` (an Adresse 0x0 per USB, mit Webseite), Anleitung mit Web-Flashern, Flash Download Tool und esptool in `docs/FLASHEN.md`. Die Update-Seite lehnt diese Datei ab. |
| 1.13.0 | **Ersatz-Broker:** neues Feld *Ersatz-Broker* in den MQTT-Einstellungen (`IP` oder `IP:Port`, leer = aus). Ist der Broker 2 Minuten nicht erreichbar, verbindet sich das Gerät mit dem Ersatz-Broker (z. B. dem Display mit eingeschaltetem Broker), prüft alle 5 Minuten, ob der Broker wieder da ist, und wechselt dann zurück. Wechsel stehen bei den Ereignissen, solange der Ersatz-Broker benutzt wird, zeigt die Karte *Ereignisse* einen Hinweis; `/api/system` meldet `mqttfb`. |
| 1.12.0 | **Webseite auf Englisch:** `#define UI_LANG "en"` in `config_local.h` (vor dem Flashen) zeigt die Seite auf Englisch, auch die Texte, die das Gerät schickt; ohne Eintrag bleibt alles Deutsch (die Release-.bin ist Deutsch). Lizenz- und Haftungstext der Über-Karte bleiben im deutschen Original. `/api/system` meldet die Sprache als `fw.lang`. |
| 1.11.6 | **Behoben: Seite blieb auf iPhone/iPad (Safari) nach dem Login leer bzw. ohne Live-Werte.** Safari schickt die Anmeldung beim WebSocket nicht mit. Die Seite holt sich jetzt nach dem Login einen Schlüssel (`/api/wstoken`, gemeinsamer Baustein `wsauth.h`) und öffnet den WebSocket damit; andere Browser gehen wie bisher. |
| 1.11.5 | Gemeinsame System-Karten aktualisiert (Uhrzeit-Karte für Geräte mit Uhr, hier ohne Wirkung). |
| 1.11.4 | **Werks-Login jetzt admin / admin** (statt `vannode2026`). Ein selbst gesetztes Passwort bleibt beim Update unverändert; nur Geräte ohne Login oder noch mit dem Werks-Passwort `vannode2026` bekommen admin / admin. |
| 1.11.3 | **Web-Login immer an:** ab Werk Benutzer `admin`, Passwort `vannode2026`. Geräte, die bisher ohne Login liefen, bekommen ihn mit diesem Update; leere Felder behalten den gespeicherten Wert, abschalten lässt sich die Anmeldung nicht mehr. USB-Befehl `noauth` setzt auf den Werks-Login zurück (statt ihn zu löschen). |
| 1.11.2 | **Gleiche System-Karten auf allen Geräten:** Firmware- & Web-Update, Einstellungen sichern, Ereignisse und Gerät (Neustart) kommen jetzt aus einem gemeinsamen Baustein (`firmware/_common/web/vannode-system.js`) und sehen überall gleich aus: Dateiauswahl als Feld mit Dateiname, Fortschrittsbalken, Prüfung der Datei wie bisher (gleiche Regeln). Sicherung: *Sichern* und *Einspielen* nebeneinander, *Einspielen* erst nach der Dateiwahl. |
| 1.11.1 | Neue Karte **Einstellungen sichern** unter dem Firmware-Update (gemeinsamer Baustein `firmware/_common/web/vannode-backup.js`): alle Einstellungen als Datei sichern und wieder einspielen. Passwörter und die Anmeldung sind nicht enthalten und bleiben beim Einspielen erhalten; WLAN, IP, Gerätename und MQTT-Server nur mit Häkchen. Läuft nur in der Web-Seite über die vorhandene `/api/config`, die Firmware selbst ist unverändert |
| 1.11.0 | SuperSense: der Node liest jetzt die SuperSense-**Empfängerbox** (SSBT…, bis 4 Sensoren). Je Tank MAC der Box und Sensornummer 1–4 wählen; nutzen Frisch- und Grauwasser dieselbe Box, teilen sie sich eine Verbindung. Prozent aus dem Rohwert (2475 = 100 %) oder aus eingetragenen Rohwerten leer / voll, der Faktor „Liter je Rohwert-Einheit“ entfällt. Die Karte zeigt alle 4 Sensoren der Box |
| 1.10.2 | Über-Karte kennt jetzt auch den Pocket-Node (gemeinsame Karte auf allen Geräte-Webseiten); keine sichtbare Änderung |
| 1.10.1 | Über-Karte: keine eigene Liste fremder Teile mehr, „Hinweise und fremde Teile“ verlinkt die zentrale NOTICE.md des Projekts |
| 1.10.0 | **SuperSense** als Gebertyp für Frisch- und Grauwasser (Pro, Solid, Laser): Füllstand über eine Bluetooth-Verbindung statt Votronic-Geber, Auswahl im Tab Wasser / Grau unter **Gebertyp**, Gerätesuche, Faktor „Liter je Rohwert-Einheit“ (Einheit noch nicht bestätigt, Standard 0,001), Rohwert, Temperatur und Status in der Web-UI, „Für App freigeben“ (30 min). MQTT statt `voltage`: `ss_raw`, `temperature`, `ble_rssi`, `ble_state`. Bluetooth startet jetzt auch ohne Gassensor, wenn ein Tank SuperSense nutzt |
| 1.9.6 | Haftungsausschluss: Über-Karte zeigt „Ohne Gewähr – Nutzung auf eigene Gefahr“ und den Markenhinweis; Lizenzköpfe (SPDX) in allen Quelldateien |
| 1.9.5 | Lizenz jetzt GNU GPL v3 mit Zusatzbedingungen (Urhebervermerk bleibt, Forks kennzeichnen, Name/Logo nicht lizenziert); Über-Karte nennt Lizenz und fremde Teile |
| 1.9.4 | Webseite: Karte **Über VanNode** unter dem Update (Logo, Version, Copyright, Lizenz, Link zum Projekt) |
| 1.9.3 | Meldet in `<prefix>/info` die Hardware (`hw`, z. B. `esp32c3`, `atoms3`), das Display zeigt sie in der Geräteliste. Die Update-Seite nennt die passende Release-Datei (`…-node-<hw>-v….bin`), auch in der Fehlermeldung bei falschem Chip |
| 1.9.2 | Gewollte Neustarts (Einstellungen speichern, Neustart-Knopf, WLAN-Rückfall) zählen in der Update-Probezeit nicht mehr als Absturz – vorher konnten drei davon ein frisches Update auf die alte Version zurückrollen |
| 1.9.1 | VanNode-Symbol links neben der Überschrift der Webseite und als Favicon |
| 1.9.0 | Neue Namen: Hostname `tanklevel-node`, Setup-WLAN, Gerätename und Release-Datei `tanklevel-node-….bin`. Topics `camper/…` und Home-Assistant-IDs bleiben |
| 1.8.1 | Update-Prüfung vergleicht auch den Chip in der Kennung (gleich wie im Browser); ein Update über den Setup-AP löst keinen WLAN-Rückfall mehr aus |
| 1.8.0 | Sichere Updates: Firmware-Kennung, Prüfung der Datei im Browser und im Gerät (falsches Gerät, falscher Chip, .merged.bin, zu groß), Fehlergrund im Klartext, installierte Version und Ereignis-Log im Web-UI |
| 1.7.0 | Absicherung gegen Aussperren: Rückfall auf die vorherige Firmware, wenn ein Update kein WLAN bekommt; geänderte WLAN-Daten werden zurückgesetzt, wenn sie nicht funktionieren |
| 1.6.0 | Firmware (.bin) und Web-Oberfläche (index.html.gz) im Web-UI unter WiFi hochladbar, ohne USB; Arduino-OTA-Dateisystem-Upload hängt LittleFS vorher aus |
| 1.5.0 | Mopeka Standard (Std Check) als weiterer Sensortyp, Propan-Anteil einstellbar |
| 1.4.0 | Mopeka-Pro-Sensoren als Gassensor (Sensortyp im Tab Gas), Füllhöhe, Temperatur und Messqualität per MQTT |
| 1.3.0 | Optionaler Login für die Web-Oberfläche (Tab MQTT), Last Will mit QoS 1 |
| 1.2.2 | ESP32-S3-Unterstützung (Pins automatisch), Sendeleistung und „AP nur als Notfall“ im Tab WiFi, Neustartgrund, Laufzeit und WLAN-Abbruchgrund in der Web-UI |
| 1.2.1 | Web-UI gzip-komprimiert (Quelle jetzt in `web/`), kompakte Tab-Leiste (Symbol über Text, passt bis 320 px) |
| 1.2.0 | Optionaler Grauwasser-Sensor an GPIO1: Votronic Tankelektrode oder Tank-Sensor FL (mit Leer/Voll-Einlernen), eigene Tankgröße, Matrix und Filter |
| 1.1.0 | Sensoren einzeln abschaltbar (`config.h` und Web-UI), AP-Name mit MAC-Endung, Live-Seite nur mit Anzeigen, Filter im Tab Wasser |
| 1.0.0 | Erste kombinierte Version aus camper-waterlevel und camper-gaslevel |
