---
title: Betrieb
---

<a class="back" href="index.html">← Startseite</a>

# Betrieb

Was alle VanNode-Geräte gemeinsam haben. Die Seiten der einzelnen Geräte verweisen hierher und nennen nur Abweichungen.

## Web-Oberfläche

Jedes Gerät hat eine eigene Webseite unter `http://<gerät>-node.local`, in derselben Optik auf allen Geräten. Sie zeigt die Live-Werte und enthält alle Einstellungen: Pins, Sensoren, WLAN, MQTT, Login. Selbst kompilieren ist dafür nicht nötig.

Die Reiter heißen überall gleich und stehen in derselben Reihenfolge:

| Reiter | Inhalt |
| --- | --- |
| **Live** | aktuelle Werte, Bedienung |
| eigene Reiter | je nach Gerät, z. B. *Sensoren*, *Tanks*, *Geräte*, *Alde* |
| **Verbindung** | Verbindungsstatus, WLAN, MQTT-Broker (auch Ersatz-Broker und Basis-Topic), Access Point; ein Knopf speichert alles, danach startet das Gerät neu |
| **Einstellungen** | Karten des Geräts, dann die gemeinsamen |
| **Debug** | nur bei einigen Geräten, unter *Einstellungen* einschalten |

Am Laptop (ab 900 px Breite) stehen die Reiter als Menü links und die Karten in zwei Spalten. Oben rechts öffnet **Schnell** ein Menü mit *Firmware-Update* und *Neu starten*.

Display und Pocket-Node sind anders aufgebaut.

Unter *Einstellungen* stehen auf allen Geräten dieselben gemeinsamen Karten in derselben Reihenfolge: *Status* (Version, Laufzeit, Speicher, letzter Neustart), *Web-Login*, *Einmal anmelden*, *Firmware- & Web-Update*, *Einstellungen sichern*, *Ereignisse* und *Gerät* (Neustart, Werkseinstellungen). Darunter öffnet die Zeile *Über VanNode* die Seite mit Version, Links, Haftung und Lizenz; am Laptop steht sie als *Über* unten im Menü.

Login ab Werk und Login vergessen: [Einrichten](einrichten.md#login-der-web-oberfläche).

## Sprache

Die Webseite auf dem Gerät ist auf Deutsch. Für eine andere Sprache die **Sprachdatei** `<gerät>-node-lang-<xx>-v<version>.json.gz` aus dem Release (z. B. `temp-node-lang-en-v1.8.0.json.gz`) auf der Karte *Firmware- & Web-Update* dazu hochladen, ohne Neustart. Die Seite erscheint danach in dieser Sprache. Eine eingespielte Sprachdatei steht auf der Karte *Firmware- & Web-Update* unter *Installiert*. Sie bleibt liegen, wenn eine neue Web-Oberfläche hochgeladen wird. Zurück auf Deutsch: dort **Sprachdatei entfernen**. Mit *Sprache dieser Seite* auf derselben Karte wechselst du nur im eigenen Browser.

Die Sprachdatei gehört zur Version des Geräts: Nach einem Update der Web-Oberfläche auch die neue Sprachdatei hochladen, sonst bleiben neue Texte deutsch. Sie braucht je nach Gerät 7–21 kB. Ältere Firmware (vor den Versionen mit Sprachdatei) kennt sie noch nicht; dort geht weiter die englische Seite `<gerät>-node-web-en-v….html.gz` statt der deutschen.

Die deutsche Seite enthält kein Wörterbuch und ist dadurch kleiner: Der Speicher für die Webseite (LittleFS) ist auf dem ESP32-C3 nur 128 kB groß, und beim Hochladen liegen alte und neue Seite kurz gleichzeitig darin. Die Übersetzung läuft im Browser und erfasst auch die Texte, die das Gerät schickt. Einstellungen, MQTT-Topics und Home-Assistant-Namen bleiben gleich; Lizenz- und Haftungstext auf *Über VanNode* bleiben im deutschen Original.

Es gibt Englisch (`en`), Französisch (`fr`) und Niederländisch (`nl`). Französisch und Niederländisch sind noch nicht von Muttersprachlern gegengelesen; Korrekturen gern als Issue. Display und Heizung haben nur Deutsch und Englisch. Weitere Sprachen kommen als Wörterbuch nach `i18n/<xx>/` im Repository ([Entwickeln](entwickeln.md#sprachdateien)).

| Gerät | Abweichung |
| --- | --- |
| display, heater | Seite ist in die Firmware eingebettet und hat beide Sprachen, Auswahl im Browser (`UI_LANG` ist nur die Werkseinstellung) |
| pocket | nur Update-Seite |

## Update

Nach der Erstinstallation per USB ([Flashen](flasher.md)) kommen alle Updates über die Web-Oberfläche, Karte *Firmware- & Web-Update*.

| Was | Datei aus dem Release | Wirkung |
| --- | --- | --- |
| Firmware | `<gerät>-node-<board>-v<version>.bin` (die Datei für **dein** Board) | Neustart, Einstellungen bleiben |
| Web-Oberfläche | `<gerät>-node-web-v<version>.html.gz` | ersetzt nur die Seite, ohne Neustart, Einstellungen bleiben |
| Sprachdatei | `<gerät>-node-lang-<xx>-v<version>.json.gz` | liegt neben der deutschen Seite, ohne Neustart ([Sprache](#sprache)) |

Ändert sich nur die Firmware, muss die Web-Oberfläche nicht neu hochgeladen werden.

**Prüfung:** Eine gewählte Datei wird schon im Browser und beim Hochladen im Gerät noch einmal geprüft, bevor etwas aktiviert wird. Abgelehnt werden eine `-full.bin` oder `.merged.bin` (komplettes Flash-Abbild für USB), Firmware für ein anderes Gerät oder einen anderen Chip und zu große Dateien. Fehler stehen im Klartext da. Die installierte Version steht auf der Karte.

Wer selbst baut, kann auch über den Netzwerk-Port der Arduino IDE aktualisieren: [Selbst bauen](ARDUINO.md#updates-ohne-usb).

## Rückfall und Schutz vor Aussperren

Damit ein Gerät erreichbar bleibt, ohne dass jemand hinmuss:

- **Rückfall nach Update:** Eine neue Firmware läuft zuerst auf Probe. Hat sie nach 5 Minuten kein WLAN oder startet sie mehr als dreimal neu, startet wieder die vorherige (sie liegt noch im zweiten App-Bereich). Ab 1 Minute stabilem WLAN gilt die neue Version als gut. Kam das Update über das Setup-WLAN, wird nur auf Neustart-Schleifen geachtet. Flashen per USB wird nie zurückgerollt.
- **WLAN-Änderung mit Rückweg:** Werden die WLAN-Daten geändert, während das Gerät verbunden ist, merkt es sich die funktionierenden. Klappt die Verbindung mit den neuen nach dem Neustart etwa 1 Minute lang nicht, kommen die alten zurück. Ist das Gerät beim Ändern nicht verbunden (Einrichtung über das Setup-WLAN), gelten die neuen Werte sofort.

## Ereignisse

Die Karte *Ereignisse* zeigt, was zuletzt passiert ist: Start mit Grund, WLAN und MQTT verbunden/getrennt, Uploads mit Ergebnis, Rückfall, gespeicherte Einstellungen. Die Liste bleibt bei Neustart, Absturz und Update erhalten, nach einem Stromausfall ist sie leer.

## Einstellungen sichern und Werkseinstellungen

*Einstellungen sichern* lädt eine JSON-Datei herunter, ohne Passwörter und Anmeldung; WLAN und MQTT-Server nur auf Wunsch. Beim Display sind Seiten, Kacheln, Automationen und Sensoren dabei. Mit *Einspielen* auf derselben Karte kommt eine Sicherung zurück aufs Gerät. *Auch WLAN, IP und Gerätename* nur für dasselbe Netz anhaken: Das WLAN-Passwort fehlt in der Sicherung, sonst ist das Gerät danach nur noch über sein Setup-WLAN erreichbar.

*Gerät → Werkseinstellungen* löscht alle Einstellungen. Danach startet das Setup-WLAN wie beim ersten Mal ([Einrichten](einrichten.md)).

## Uhrzeit

Geräte mit Uhr (Display, Heizung, ble, battery) fragen NTP und den Router. Ohne Internet übernimmt die Webseite die Zeit vom Browser (Handy, Tablet oder Rechner; Karte *Uhrzeit*, auch von Hand setzbar).

## MQTT und Ersatz-Broker

Alle Geräte melden sich unter `camper/<gerät>/…` am Broker, Werte retained, `…/status` = `online`/`offline` als Last Will, Diagnose unter `…/info`. Das ganze Schema und alle Topics: [MQTT-Topics](TOPICS.md).

**Ersatz-Broker:** In den MQTT-Einstellungen lässt sich ein *Ersatz-Broker (optional)* eintragen. Ist der Broker 2 Minuten nicht erreichbar, verbindet sich das Gerät mit dem Ersatz-Broker und wechselt zurück, sobald der Broker wieder da ist; die Web-Oberfläche zeigt das an. Als Ersatz-Broker eignet sich das Display mit eingeschaltetem Notfall-Broker ([Display](../firmware/display/README.md#eigener-broker-notfall)).

## Home Assistant

Home Assistant ist eine Option, keine Voraussetzung. Jedes Gerät meldet sich per MQTT-Discovery unter `homeassistant/…` als ein Gerät mit allen Werten. Die IDs bleiben über Updates gleich.

## Warnungen

Grenzwerte, Heizungsfehler, Batterie-, Tank-, Frost- und Wetter-Warnungen zeigt das Display in der Status-Kachel und als Band in der Kopfzeile, auf Wunsch auch per Pushover aufs Handy: [Display – Warnungen](../firmware/display/doku/warnungen.md#warnungen). In Home Assistant gibt es dieselben Alarme als Binärsensoren.

**Weiter:** [Selbst bauen](ARDUINO.md) – mit eigenen Einstellungen kompilieren.
